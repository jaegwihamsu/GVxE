#!/usr/bin/env python3
"""GVxE launcher: installs dependencies, updates, builds and runs the game.

Opens a small window. Use  --console  to run in a terminal without it.
"""
import datetime
import os
import queue
import shutil
import subprocess
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
os.chdir(HERE)
PKGS = ["g++", "libsdl2-dev", "libsdl2-ttf-dev"]
SOURCES = ["jogo.cpp", "sim.h", "art.h"]
LOG = "gvxe.log"


def log(text):
    try:
        with open(LOG, "a") as f:
            f.write(f"[{datetime.datetime.now():%Y-%m-%d %H:%M:%S}] launcher: {text}\n")
    except OSError:
        pass


def run(cmd, say):
    """Runs a command, showing its output. Failures are written to the log."""
    say("$ " + " ".join(cmd))
    try:
        p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    except OSError as e:
        say(str(e))
        log(str(e))
        return False
    out = []
    for line in p.stdout:
        out.append(line.rstrip())
        say(out[-1])
    p.wait()
    if p.returncode:
        log(f"{cmd[0]} failed with code {p.returncode}:\n" + "\n".join(out[-80:]))
    return p.returncode == 0


def missing(pkgs):
    if not shutil.which("dpkg"):
        return []
    return [p for p in pkgs if subprocess.run(["dpkg", "-s", p], capture_output=True).returncode]


def install(pkgs, say):
    say("Installing: " + " ".join(pkgs))
    if os.geteuid() == 0:
        root = []
    elif shutil.which("sudo") and sys.stdin and sys.stdin.isatty():
        root = ["sudo"]
    else:
        root = ["pkexec"]  # graphical password prompt
    if run(root + ["apt-get", "install", "-y"] + pkgs, say):
        return True
    say("Install failed. As administrator run: apt-get update && apt-get install " + " ".join(pkgs))
    return False


def needs_build():
    if not os.path.exists("jogo"):
        return True
    built = os.path.getmtime("jogo")
    return any(os.path.exists(f) and os.path.getmtime(f) > built for f in SOURCES)


def build(say):
    need = missing(PKGS)
    if need and not install(need, say):
        return False
    absent = [f for f in SOURCES if not os.path.exists(f)]
    if absent:
        say("Missing files: " + ", ".join(absent))
        log("missing files: " + ", ".join(absent))
        return False
    try:
        flags = subprocess.check_output(["sdl2-config", "--cflags", "--libs"], text=True).split()
    except (OSError, subprocess.CalledProcessError) as e:
        say(f"sdl2-config failed: {e}")
        log(f"sdl2-config failed: {e}")
        return False
    say("Building the game...")
    # Build under a temporary name, so a failed build keeps the last working game.
    cmd = ["g++", "-std=c++17", "-O2", "-rdynamic", "jogo.cpp", "-o", "jogo.new"] + flags + ["-lSDL2_ttf"]
    if not run(cmd, say):
        say("BUILD FAILED. The previous version was kept. Details are in " + LOG)
        return False
    os.replace("jogo.new", "jogo")
    say("Build finished.")
    return True


def update(say):
    if os.path.isdir(".git") and shutil.which("git"):
        if not run(["git", "pull", "--ff-only"], say):
            say("Could not download new code. Building the files in this folder.")
    else:
        say("Not a git folder: building the files you have here.")
    return build(say)


def play(say, hide=lambda: None, show=lambda: None):
    if needs_build() and not build(say):
        if not os.path.exists("jogo"):
            return False
        say("Starting the previous version instead.")
    hide()
    try:
        code = subprocess.call([os.path.join(HERE, "jogo")])
    finally:
        show()
    if code:
        log(f"game exited with code {code}")
        say(f"The game closed with an error (code {code}). See {LOG}")
    return code == 0


def window(tk):
    root = tk.Tk()
    root.title("GVxE launcher")
    root.configure(bg="#191b1c")
    tk.Label(root, text="\u2605  GVxE  \u2605", font=("Courier", 26, "bold"), bg="#7a1c16", fg="#ffd23f", pady=10).pack(fill="x")
    bar = tk.Frame(root, bg="#191b1c")
    bar.pack(fill="x", padx=10, pady=10)
    box = tk.Text(root, width=76, height=16, bg="#0b0c0d", fg="#c8c8b8", font=("Courier", 9), state="disabled", wrap="word")
    box.pack(fill="both", expand=True, padx=10, pady=(0, 10))
    messages = queue.Queue()
    buttons = []
    busy = [False]

    def write(text, clear=False):
        box.configure(state="normal")
        if clear:
            box.delete("1.0", "end")
        box.insert("end", text + "\n")
        box.see("end")
        box.configure(state="disabled")

    def say(text):
        messages.put(("say", text))

    def work(job):
        if busy[0]:
            return
        busy[0] = True
        for b in buttons:
            b.configure(state="disabled")

        def body():
            try:
                job()
            except Exception as e:  # show it, never die silently
                log(repr(e))
                say(f"Error: {e}")
            messages.put(("done", ""))

        threading.Thread(target=body, daemon=True).start()

    def pump():
        while not messages.empty():
            kind, text = messages.get()
            if kind == "say":
                write(text)
            elif kind == "hide":
                root.withdraw()
            elif kind == "show":
                root.deiconify()
            else:
                busy[0] = False
                for b in buttons:
                    b.configure(state="normal")
        root.after(100, pump)

    def show_log():
        try:
            with open(LOG, errors="replace") as f:
                write("".join(f.readlines()[-200:]) or "The log is empty.", clear=True)
        except OSError:
            write("No errors logged yet.", clear=True)

    def close():
        if busy[0]:
            write("Please wait: still working.")
        else:
            root.destroy()

    actions = [
        ("PLAY", lambda: work(lambda: play(say, lambda: messages.put(("hide", "")), lambda: messages.put(("show", ""))))),
        ("UPDATE", lambda: work(lambda: update(say))),
        ("SHOW LOG", show_log),
        ("QUIT", close),
    ]
    for name, action in actions:
        b = tk.Button(bar, text=name, command=action, font=("Courier", 12, "bold"), bg="#3a3f42", fg="#f0e8d8",
                      activebackground="#7a1c16", activeforeground="#ffd23f", width=10, relief="ridge", bd=3)
        b.pack(side="left", expand=True, fill="x", padx=3)
        if name != "SHOW LOG":
            buttons.append(b)
    root.protocol("WM_DELETE_WINDOW", close)
    write("PLAY starts the game (and builds it first if the code changed).")
    write("UPDATE downloads new code (git folders) and builds it.")
    pump()
    root.mainloop()


def console():
    if "--update" in sys.argv:
        update(print)
    sys.exit(0 if play(print) else 1)


def main():
    if "--console" in sys.argv:
        console()
    try:
        import tkinter as tk
    except ImportError:
        if not os.environ.get("GVXE_TK") and missing(["python3-tk"]) and install(["python3-tk"], print):
            os.environ["GVXE_TK"] = "1"
            os.execv(sys.executable, [sys.executable, os.path.abspath(__file__)] + sys.argv[1:])
        log("tkinter is not available, using the console")
        console()
    try:
        window(tk)
    except tk.TclError as e:  # no display
        log(f"cannot open the window: {e}")
        console()


if __name__ == "__main__":
    main()
