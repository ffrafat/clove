"""Runs the changed start script against stand-ins for the menu, home screen and games. Usage: test_startup.py START.NEW"""
import os, re, subprocess, sys, tempfile
src = open(sys.argv[1]).read()
def scenario(name, home, menu, want, first=None, flag=False, limit=12):
    """home/menu: what each does on its 1st, 2nd... start; the fake poweroff ends the run."""
    with tempfile.TemporaryDirectory() as d:
        c = d + "/mnt/mmc/CFW"; os.makedirs(c + "/retroarch"); os.makedirs(c + "/autostart"); os.makedirs(d + "/bin"); os.makedirs(d + "/sys"); os.makedirs(d + "/dev")
        log = d + "/log"; open(log, "w").close()
        def script(path, body): open(path, "w").write("#!/bin/sh\n" + body); os.chmod(path, 0o755)
        acts = {"games": "exit 10", "crash": "kill -SEGV $$", "off": f"touch {c}/shutdown.flag; exit 0", "killed": "exit 142", "restart": f"touch {d}/dev/clove-restart {c}/shutdown.flag; exit 0", "home": f"printf '#!/bin/sh\\nexport LANG=en\\n/mnt/mmc/CFW/retroarch/retroarch\\nexit $?\\n' > {c}/retroarch/command.sh",
                "play": f"printf '#!/bin/sh\\necho game >> {log}\\n' > {c}/retroarch/command.sh; chmod +x {c}/retroarch/command.sh"}
        acts["save+off"] = acts["play"] + "; " + acts["off"]
        def steps(who, seq):
            return f'[ "$1" = restorecpu ] && exit 0\necho {who} >> {log}\nn=$(grep -c "^{who}$" {log})\ncase $n in\n' + "".join(f"{i+1}) {acts[a]};;\n" for i, a in enumerate(seq)) + f"*) echo EXTRA >> {log}; {acts['off']};;\nesac\n"
        script(c + "/main", steps("menu", menu))
        if home is not None: os.makedirs(c + "/clove"); script(c + "/clove/home.sh", steps("home", home)); script(c + "/clove/clove", "")
        if first: script(c + "/retroarch/command.sh", f"echo game >> {log}\n")
        if flag: open(c + "/shutdown.flag", "w").close()
        for t in ("mount", "sync", "find", "sleep"): script(f"{d}/bin/{t}", "")
        script(d + "/bin/reboot", f"echo reboot >> {log}; kill -9 $PPID\n"); script(d + "/bin/poweroff", f"echo poweroff >> {log}; kill -9 $PPID\n")
        s = re.sub(r"(echo [^\n]*> )/sys/\S+", rf"\g<1>{d}/sys/x", src).replace("/mnt/", d + "/mnt/").replace("/dev/clove", d + "/dev/clove")
        s = s.replace("grep -qx " + d, "grep -qx ")    # the marker inside command.sh keeps its real path
        open(c + "/start", "w").write(s)
        try: subprocess.run([sys.argv[2] if len(sys.argv) > 2 else "/bin/dash", c + "/start"], env={"PATH": d + "/bin:/usr/bin:/bin"}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=limit)
        except subprocess.TimeoutExpired: open(log, "a").write("TIMEOUT\n")
        got = open(log).read().split(); ok = got == want.split(); print("ok  " if ok else "FAIL", name, "" if ok else got); return ok
R = [scenario("turn off from home", ["off"], [], "home poweroff"),
     scenario("restart from home", ["restart"], [], "home reboot"),
     scenario("game, home, restart", ["games", "restart"], ["play", "home"], "home menu game menu home reboot"),
     scenario("Games, play twice, off from menu", ["games"], ["play", "play", "off"], "home menu game menu game menu poweroff"),
     scenario("Games, then Home button, then off", ["games", "off"], ["home"], "home menu home poweroff"),
     scenario("play, Home, Games, play, Home, off", ["games", "games", "off"], ["play", "home", "play", "home"], "home menu game menu home menu game menu home poweroff"),
     scenario("home crashes: GarlicOS menu opens", ["crash"], ["play", "off"], "home menu game menu poweroff"),
     scenario("home hangs and is stopped", ["killed"], ["off"], "home menu poweroff"),
     scenario("home not installed", None, ["play", "off"], "menu game menu poweroff"),
     scenario("resume the saved game at boot, then home", ["off"], [], "game home poweroff", first=True, flag=True),
     scenario("power off with a game saved for resume", ["games"], ["save+off"], "home menu game poweroff")]
sys.exit(not all(R))
