"""Prints a macOS crash report (.ips: a line of JSON, then JSON) as text: why, and the stack of every thread, the crashed one first."""
import json
import sys


def main(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        head = json.loads(f.readline())
        body = json.loads(f.read())
    print(f"{path}\n{head.get('app_name')} {head.get('app_version')}, {head.get('timestamp')}")
    for key in ("exception", "termination", "asi", "lastExceptionBacktrace"):
        if key in body and key != "lastExceptionBacktrace":
            print(f"{key}: {json.dumps(body[key])}")
    images = body.get("usedImages", [])

    def frames(stack):
        for n, x in enumerate(stack):
            i = x.get("imageIndex", -1)
            image = images[i].get("name", "?") if 0 <= i < len(images) else "?"
            where = f"{x['symbol']} + {x.get('symbolLocation', 0)}" if "symbol" in x else f"offset {x.get('imageOffset', 0):#x}"
            source = f"  ({x['sourceFile']}:{x.get('sourceLine')})" if "sourceFile" in x else ""
            print(f"  {n:3} {image:28} {where}{source}")

    if "lastExceptionBacktrace" in body:
        print("last exception:")
        frames(body["lastExceptionBacktrace"])
    threads = list(enumerate(body.get("threads", [])))
    threads.sort(key=lambda t: not t[1].get("triggered", False))
    for n, t in threads:
        print(f"thread {n} {t.get('name') or t.get('queue') or ''}{'  <- CRASHED' if t.get('triggered') else ''}")
        frames(t.get("frames", []))


main(sys.argv[1])
