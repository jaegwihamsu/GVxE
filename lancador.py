#!/usr/bin/env python3
"""Launcher: installs dependencies, updates, builds and runs GVxE."""
import os, shutil, subprocess, sys
os.chdir(os.path.dirname(os.path.abspath(__file__)))
PKGS = ["g++", "libsdl2-dev", "libsdl2-ttf-dev"]
def ok(p):
    return subprocess.run(["dpkg", "-s", p], capture_output=True).returncode == 0
falta = [p for p in PKGS if not ok(p)]
if falta:
    print("Installing:", *falta)
    root = [] if os.geteuid() == 0 else ["sudo" if shutil.which("sudo") else "pkexec"]
    if subprocess.run(root + ["apt-get", "install", "-y"] + falta).returncode:
        sys.exit("Failed. Run as root: apt-get update && apt-get install " + " ".join(falta))
if os.path.isdir(".git"):
    subprocess.run(["git", "pull", "--ff-only"])
if not os.path.exists("jogo") or os.path.getmtime("jogo.cpp") > os.path.getmtime("jogo"):
    print("Building...")
    flags = subprocess.check_output(["sdl2-config", "--cflags", "--libs"], text=True).split()
    r = subprocess.run(["g++", "-std=c++17", "-O2", "jogo.cpp", "-o", "jogo"] + flags + ["-lSDL2_ttf"],
                       capture_output=True, text=True)
    if r.returncode:
        open("erro.log", "w").write(r.stderr)
        sys.exit(r.stderr[:3000] + "\nError saved to erro.log")
os.execv("./jogo", ["./jogo"])
