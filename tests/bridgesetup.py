#!/usr/bin/env python3
"""lincpc-bridge install and uninstall (bridge/LinCPC.Bridge/Setup.cs, plan item 253): the files they write, and what they
ask of systemd or launchd. Nothing is installed: the home directory is one of the test's, and in the place of systemctl
and launchctl stand scripts that write down what they are asked.

    python3 tests/bridgesetup.py lincpc-bridge      (make test-bridgesetup) the program as make bridge publishes it
"""
import os, plistlib, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = 0


def check(what, ok, show=None):
    global bad
    print(("ok:   " if ok else "FAIL: ") + what)
    if not ok:
        bad += 1
        if show is not None:
            print("      " + str(show)[:1500])


def main():
    program = os.path.abspath(sys.argv[1])
    home = tempfile.mkdtemp(prefix="bridge setup ")         # (with a blank in it)
    bin_ = os.path.join(home, "bin")
    os.makedirs(bin_)
    asked = os.path.join(home, "asked")
    for name in ("systemctl", "launchctl"):
        with open(os.path.join(bin_, name), "w") as f:
            f.write('#!/bin/sh\necho "%s $*" >>"%s"\n[ ! -e "%s/broken" ]\n' % (name, asked, home))
        os.chmod(os.path.join(bin_, name), 0o755)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("XDG_", "DBUS_"))}
    env.update(HOME=home, PATH=bin_ + ":/usr/bin:/bin")

    def run(*words):
        open(asked, "w").close()
        r = subprocess.run([program, *words], env=env, cwd=home, capture_output=True, text=True, timeout=60)
        return r.returncode, r.stdout + r.stderr, open(asked).read().split("\n")[:-1]

    mac = sys.platform == "darwin"
    conf = os.path.join(home, "Library/Application Support/lincpc-bridge" if mac else ".config/lincpc-bridge", "lincpc-bridge.conf")
    job = os.path.join(home, "Library/LaunchAgents/com.lincpc.bridge.plist" if mac else ".config/systemd/user/lincpc-bridge.service")
    code, said, calls = run("install", "--lan", "--nonsense")
    check("a word that is none: said, and nothing is written", code == 2 and "--nonsense" in said and not os.path.exists(conf) and not os.path.exists(job) and not calls, (code, said, calls))
    code, said, calls = run("uninstall")
    check("nothing there to take away", code == 1 and "not installed" in said, (code, said))

    os.makedirs(os.path.join(home, "my maps"))
    code, said, calls = run("install", "gmail", "--lan", "--port", "6199", "--data", "my maps", "--browser", "none")
    check("install", code == 0 and "http://127.0.0.1:6199/" in said, (code, said))
    check("its settings: each in a line, a file by its whole path",
          open(conf).read().split("\n")[1:] == ["gmail", "--lan", "--port 6199", '--data "%s/my maps"' % home, "--browser none", ""], open(conf).read())
    text = open(job).read()
    if mac:
        p = plistlib.loads(text.encode())
        check("the job for launchd", p["ProgramArguments"] == [program, "--conf", conf] and p["RunAtLoad"] and p["KeepAlive"] == {"SuccessfulExit": False}, text)
        check("and it is started", calls[-1].startswith("launchctl bootstrap gui/") and calls[-1].endswith(job), calls)
    else:
        check("the unit for systemd", 'ExecStart="%s" --conf "%s"\n' % (program, conf) in text and "WantedBy=default.target" in text, text)
        check("and it is started", calls == ["systemctl --user " + w for w in ("daemon-reload", "enable lincpc-bridge.service", "restart lincpc-bridge.service")], calls)
        if shutil.which("systemd-analyze"):
            r = subprocess.run(["systemd-analyze", "--user", "verify", job], capture_output=True, text=True)
            check("which systemd finds nothing wrong with", r.returncode == 0 and "lincpc-bridge" not in r.stderr, r.stderr)

    # the program takes what it wrote
    p = subprocess.Popen([program, "--conf", conf], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    lines = [p.stdout.readline() for _ in range(3)]
    p.terminate()
    p.wait(20)
    check("the program runs with them", all(any(k in l for l in lines) for k in ("IMAP: 0.0.0.0:1143", "SMTP: 0.0.0.0:1025", "WEB: 0.0.0.0:6199")), lines)

    code, said, calls = run("install")
    check("again with others: those", code == 0 and open(conf).read().count("\n") == 1 and "this PC only" in said, (code, said, open(conf).read()))
    open(os.path.join(home, "broken"), "w").close()
    code, said, _ = run("install")
    check("no such service manager that works: said, with what to do by hand", code == 1 and conf.split(home)[1] in said if not mac else code == 1, (code, said))
    os.remove(os.path.join(home, "broken"))
    code, said, calls = run("uninstall")
    check("uninstall", code == 0 and not os.path.exists(job) and not os.path.exists(conf) and ("bootout" if mac else "disable --now") in calls[0], (code, said, calls))
    shutil.rmtree(home)
    print("bridgesetup: all ok" if not bad else "bridgesetup: %d FAILED" % bad)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
