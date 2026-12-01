#!/usr/bin/env python3
"""Validates the export profiles against export-profile.schema.json with whatever `jsonschema` is
installed, through every reference-resolution mechanism that version offers:
  - the legacy RefResolver (the only one before jsonschema 4.18; kept, deprecated, in later versions), and
  - a `referencing` registry (jsonschema 4.18 and later).
The schema is registered under its own absolute $id in both, so no reference is ever looked up remotely.

`jsonschema` is optional (not a repository dependency). Without it, or without a Draft 2020-12 validator,
nothing is validated and that is reported as a skip with the reason, never as a pass.

As a script: exit 0 = every profile valid, 1 = a profile or the schema is invalid, 77 = skipped (reason
printed; ctest maps 77 to "Skipped"). The unit tests in test_export_profiles.py use the same functions.
"""
import importlib
import importlib.metadata
import json
import sys
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROFILES = ROOT / 'schema' / 'export-profiles'
SCHEMA = PROFILES / 'export-profile.schema.json'
SKIP = 77


def load_schema():
    return json.loads(SCHEMA.read_text(encoding='utf-8'))


def load_profiles():
    return {p.stem: json.loads(p.read_text(encoding='utf-8'))
            for p in sorted(PROFILES.glob('*.json')) if p.name != SCHEMA.name}


def validators(schema):
    """Returns ([(label, validator), ...], None), or ([], reason) when nothing can validate.
    Raises jsonschema's SchemaError if the schema itself is invalid (a failure, not a skip)."""
    try:
        jsonschema = importlib.import_module('jsonschema')
    except ImportError:
        return [], 'jsonschema is not installed'
    try:
        version = importlib.metadata.version('jsonschema')
    except importlib.metadata.PackageNotFoundError:
        version = 'of unknown version'
    cls = getattr(jsonschema, 'Draft202012Validator', None)
    if cls is None:
        return [], f'jsonschema {version} has no Draft 2020-12 validator (needs 4.0 or later)'
    cls.check_schema(schema)

    found = []
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', DeprecationWarning)
        resolver_cls = getattr(jsonschema, 'RefResolver', None)
        if resolver_cls is not None:
            resolver = resolver_cls(base_uri=schema['$id'], referrer=schema, store={schema['$id']: schema})
            found.append((f'jsonschema {version}, RefResolver', cls(schema, resolver=resolver)))
    try:
        registry_mod = importlib.import_module('referencing')
        drafts = importlib.import_module('referencing.jsonschema')
    except ImportError:
        pass
    else:
        registry = registry_mod.Registry().with_resource(schema['$id'], drafts.DRAFT202012.create_resource(schema))
        try:
            found.append((f'jsonschema {version}, referencing registry', cls(schema, registry=registry)))
        except TypeError:
            pass   # jsonschema before 4.18 takes no registry
    if not found:
        return [], f'jsonschema {version} offers neither a RefResolver nor a referencing registry'
    return found, None


def errors(validator, instance):
    with warnings.catch_warnings():
        warnings.simplefilter('ignore', DeprecationWarning)
        return sorted(f'{list(e.absolute_path)}: {e.message}' for e in validator.iter_errors(instance))


def main():
    schema = load_schema()
    found, reason = validators(schema)
    if not found:
        print(f'SKIP: {reason}; the profiles were not validated against the JSON schema')
        return SKIP
    profiles = load_profiles()
    failed = False
    for label, v in found:
        for stem, profile in profiles.items():
            for e in errors(v, profile):
                print(f'FAIL [{label}] {stem}: {e}')
                failed = True
        print(f'{"FAIL" if failed else "OK"} [{label}]: {len(profiles)} profiles checked')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
