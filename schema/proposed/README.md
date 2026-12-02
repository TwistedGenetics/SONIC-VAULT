# Proposed schema changes

The lead is the single schema and migration owner (D-29). Streams propose changes here as
`<stream letter>-<topic>.sql`, written as a migration on top of the current schema, with a test that
applies it to a fresh database at the current version and checks the result. The lead assigns the
migration number at integration and records it in docs/registers/migration-register.md.
Never add files to schema/migrations/ or entries to modules/sv_db from a stream branch.
