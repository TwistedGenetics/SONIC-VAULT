"""Which object file each r8brain function of a finished program comes from (ADR-0045, criterion R3; GNU ld).
  kept_copies.py BUILDDIR TARGET...      links every target once more with a map, into a temporary folder, and reads the map.
Exit code 1 when a kept copy comes from a file that is not compiled with -ffp-contract=off, or when a program has none."""
import json, os, re, shlex, subprocess, sys, tempfile

def flagged(build):
    """object file name -> whether the last contraction option of its command is off"""
    out = {}
    for e in json.load(open(os.path.join(build, "compile_commands.json"))):
        options = re.findall(r"-ffp-contract=\S+", e["command"]); o = re.search(r" -o (\S+)", e["command"]).group(1)
        out[os.path.normpath(o)] = bool(options) and options[-1] == "-ffp-contract=off"
    return out

def main(build, targets):
    flags = flagged(build); bad = 0
    for given in targets:                        # TARGET, or TARGET=NAME where the program has another name (SonicVaultApp=SonicVault)
        target, _, output = given.partition("="); output = output or target
        lines = subprocess.run(["ninja", "-C", build, "-t", "commands", target], check=True, capture_output=True, text=True).stdout.splitlines()
        command = next(l for l in reversed(lines) if re.search(rf" -o (\S*/)?{re.escape(os.path.basename(output))} ", l) and " -c " not in l)
        command = next(p for p in command.split(" && ") if " -o " in p)
        with tempfile.TemporaryDirectory() as d:
            command = re.sub(r" -o \S+", f" -o {d}/program", command, count=1) + f" -Wl,-Map={d}/map"
            subprocess.run(shlex.split(command), cwd=build, check=True)
            text = open(f"{d}/map").read()
        kept = text[text.index("Linker script and memory map"):]
        found = re.findall(r"^ \.text\.(\S*3r8b\S*)\s+0x0*([0-9a-f]+)\s+0x[0-9a-f]+ (\S+)$", kept, re.M)
        found = [(f, o) for f, address, o in found if int(address, 16)]
        by = {}
        for f, o in found: by.setdefault(o, []).append(f)
        print(f"{target}: {len(found)} kept r8brain functions")
        for o, functions in sorted(by.items()):
            m = re.match(r"(.*/)?lib(\w+)\.a\((.+)\)$", o)
            hits = [k for k in flags if (f"/{m.group(2)}.dir/" in k and k.endswith("/" + m.group(3)))] if m else [k for k in flags if k == os.path.normpath(o)]
            good = len(hits) > 0 and all(flags[k] for k in hits)
            bad += not good
            print(f"   {len(functions):4d} from {o}: {'without fused arithmetic' if good else 'NOT KEPT FROM FUSING' if hits else 'NO COMPILE COMMAND FOUND'}")
        bad += not found
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main(os.path.abspath(sys.argv[1]), sys.argv[2:]))
