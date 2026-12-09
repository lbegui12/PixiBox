"""La bibliothèque wolfSSL de PlatformIO n'a pas de filtre de sources : elle compile
aussi ses tests et benchmarks (inutiles, et cassés hors ESP-IDF). On les exclut."""
Import("env")

for motif in ("*/wolfcrypt/test/*", "*/wolfcrypt/benchmark/*"):
    env.AddBuildMiddleware(lambda node: None, motif)
