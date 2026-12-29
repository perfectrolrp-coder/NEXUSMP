# SQLite runtime distribution

The included Linux x86-64 libsqlite3.so.0 (SQLite 3.46.1, reported by
sqlite3_libversion) is copied from the development system's installed runtime.
Its copyright notice is in COPYRIGHT. SQLite core is public domain. The
engine uses the public SQLite C ABI dynamically, with prepared statements;
it does not include SQLite source code. On other platforms provide a trusted,
compatible system library. This bundled version is a development dependency,
not a security certification.
