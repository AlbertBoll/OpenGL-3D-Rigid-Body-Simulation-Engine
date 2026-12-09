import os


def output_root(repo, config):
    directory = repo / "bin"
    if os.name == "nt" and config == "Release":
        directory /= "Development"
    return directory / config
