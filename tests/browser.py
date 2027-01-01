"""A browser without a window for tests of pages: Chromium (BROWSER=, or one that is installed), spoken to over a pipe in its
DevTools' way. Nothing but what the test serves is opened."""
import json, os, shutil, subprocess, tempfile, time

NAMES = ("chrome-headless-shell", "chromium", "chromium-browser", "google-chrome", "google-chrome-stable")


def found():
    return os.environ.get("BROWSER") or next(filter(None, map(shutil.which, NAMES)), None)


class Browser:
    def __init__(self, path=None):
        self.home = tempfile.mkdtemp(prefix="browser")
        down, self.out = os.pipe()
        self.back, up = os.pipe()
        # (the pipes are 3 and 4 for the browser)
        self.p = subprocess.Popen(["bash", "-c", 'exec "$0" "$@" 3<&%d 4>&%d' % (down, up), path or found(), "--remote-debugging-pipe", "--headless", "--no-sandbox", "--disable-gpu",
                                   "--no-first-run", "--disable-background-networking", "--user-data-dir=" + self.home, "about:blank"],
                                  pass_fds=(down, up), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(down)
        os.close(up)
        self.n, self.rest, self.session, self.asked = 0, b"", None, []
        t = self.call("Target.createTarget", url="about:blank")["targetId"]
        self.session = self.call("Target.attachToTarget", targetId=t, flatten=True)["sessionId"]
        self.call("Page.enable")

    def call(self, what, **args):
        self.n += 1
        m = dict(id=self.n, method=what, params=args)
        if self.session:
            m["sessionId"] = self.session
        os.write(self.out, json.dumps(m).encode() + b"\0")
        while True:
            m = self.hear()
            if m.get("method") == "Page.javascriptDialogOpening":       # confirm, prompt: yes, with what it proposes
                self.asked.append(m["params"]["message"])
                os.write(self.out, json.dumps(dict(id=0, sessionId=self.session, method="Page.handleJavaScriptDialog",
                                                   params=dict(accept=True, promptText=m["params"].get("defaultPrompt", "")))).encode() + b"\0")
            if m.get("id") == self.n:
                if "error" in m:
                    raise RuntimeError(m["error"])
                return m["result"]

    def hear(self):
        while b"\0" not in self.rest:
            b = os.read(self.back, 1 << 20)
            if not b:
                raise RuntimeError("the browser is gone")
            self.rest += b
        m, self.rest = self.rest.split(b"\0", 1)
        return json.loads(m)

    def js(self, text):
        """what an expression gives; await is allowed"""
        r = self.call("Runtime.evaluate", expression=text, awaitPromise=True, returnByValue=True, userGesture=True)
        if "exceptionDetails" in r:
            raise RuntimeError(json.dumps(r["exceptionDetails"])[:1500])
        return r["result"].get("value")

    def wait(self, text, seconds=20):
        """until an expression is true, over a change of pages too"""
        end = time.time() + seconds
        while time.time() < end:
            try:
                if self.js("!!(%s)" % text):
                    return True
            except RuntimeError:
                pass
            time.sleep(.05)
        return False

    def go(self, url):
        self.js("window.left = 1")
        self.call("Page.navigate", url=url)
        self.wait("!window.left && document.readyState == 'complete'")

    def picture(self, path):
        import base64
        open(path, "wb").write(base64.b64decode(self.call("Page.captureScreenshot", format="png")["data"]))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.p.kill()
        self.p.wait()
        os.close(self.out)
        os.close(self.back)
        shutil.rmtree(self.home, ignore_errors=True)
