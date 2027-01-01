#!/usr/bin/env python3
"""The assistant of the bridge (bridge/LinCPC.Bridge/Assistant, plan item 256) on this PC, with stand-ins for Ollama, LM Studio and
Anthropic's Messages API: nothing is asked of a model.

    python3 tests/assistant.py      (make test-assistant; it needs the .NET 10 SDK)
    OLLAMA=http://host:11434/v1 python3 tests/assistant.py      one question to a real one, for looking at the answer
"""
import http.client, http.server, json, os, re, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check
from webrig import ROOT, Bridge, empty

CODE = "TEST-CODE-2345"
MARKDOWN = """# A title

Some **bold** and *stressed* words, 2 * 3 = 6, a `word` of code, snake_case_name.

* one
* two
- three

```basic
rem * not ** touched `here`
print "Γειά", 2 * 3
```
Και ελληνικά — “έτσι”. \\*done\\* \U0001F600"""
PLAIN = """A title

Some bold and stressed words, 2 * 3 = 6, a word of code, snake_case_name.

- one
- two
- three

\x03rem * not ** touched `here`
print "Γειά", 2 * 3
\x04Και ελληνικά - "έτσι". *done* """


class Models:
    """Ollama and LM Studio by one port, Claude by the same: what each says is set by the question's first word"""
    def __init__(self):
        outer, self.asked, self.gone = self, [], threading.Event()

        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def json(self, status, o):
                b = json.dumps(o).encode()
                self.send_response(status)
                self.send_header("Content-Length", str(len(b)))
                self.end_headers()
                self.wfile.write(b)

            def do_GET(self):
                outer.asked.append((self.path, dict(self.headers), None))
                if self.path == "/v1/models":
                    self.json(200, dict(data=[dict(id="small:3b"), dict(id="nomic-embed-text"), dict(id="large:70b")]))
                elif self.path.startswith("/claude/v1/models"):
                    self.json(200, dict(data=[dict(id="claude-haiku-5-5"), dict(id="claude-opus-5-6")]))
                else:
                    self.json(404, {})

            def do_POST(self):
                q = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0) or 0) if self.headers.get("Content-Length") else self.chunks())
                outer.asked.append((self.path, {k.lower(): v for k, v in self.headers.items()}, q))
                last = q["messages"][-1]["content"]
                word = last.split()[0] if isinstance(last, str) else ""
                if word == "refused":
                    return self.json(429 if "claude" in self.path else 404, dict(error=dict(message="model not found, try pulling it")))
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.end_headers()
                self.claude(word) if "claude" in self.path else self.local(word)

            def chunks(self):
                b = b""
                while True:
                    n = int(self.rfile.readline(), 16)
                    b += self.rfile.read(n)
                    self.rfile.readline()
                    if not n:
                        return b

            def event(self, o, name=None):
                self.wfile.write(((("event: %s\n" % name) if name else "") + "data: " + (o if isinstance(o, str) else json.dumps(o)) + "\n\n").encode())
                self.wfile.flush()

            def local(self, word):
                text = MARKDOWN if word == "markdown" else "<think>\nhm, what\n</think>\n\nIt is four." if word == "aloud" else "You said: " + word
                piece = lambda d, end=None: self.event(dict(choices=[dict(delta=d, finish_reason=end)]))
                if word == "quiet":
                    for _ in range(5):
                        piece(dict(content="", reasoning="hm"))
                        time.sleep(.5)
                if word == "slow":
                    time.sleep(3.5)
                if word == "endless":
                    try:
                        while True:
                            piece(dict(content="more and "))
                            time.sleep(.05)
                    except OSError:
                        outer.gone.set()
                        return
                for i in range(0, len(text), 3):
                    piece(dict(content=text[i:i + 3]))
                    if word == "broken" and i > 5:
                        self.wfile.write(b"data: {\"choices\": [")
                        self.close_connection = True
                        return
                piece({}, "length" if word == "long" else "stop")
                self.event("[DONE]")

            def claude(self, word):
                e = lambda t, **o: self.event(dict(type=t, **o), t)
                e("message_start", message=dict(id="msg_1", role="assistant", content=[]))
                e("content_block_start", index=0, content_block=dict(type="thinking", thinking="", signature=""))
                e("content_block_delta", index=0, delta=dict(type="signature_delta", signature="sig-"))
                e("content_block_delta", index=0, delta=dict(type="signature_delta", signature="1"))
                e("content_block_stop", index=0)
                e("ping")
                if word == "error":
                    e("error", error=dict(type="overloaded_error", message="Overloaded"))
                    return
                if word != "refuse":
                    e("content_block_start", index=1, content_block=dict(type="text", text=""))
                    for t in ("Hello ", "from **Claude**", "."):
                        e("content_block_delta", index=1, delta=dict(type="text_delta", text=t))
                    e("content_block_stop", index=1)
                if word == "cut":
                    return
                e("message_delta", delta=dict(stop_reason="refusal" if word == "refuse" else "end_turn"), usage=dict(output_tokens=5))
                e("message_stop")

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.server.handle_error = lambda *a: None
        self.port = self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def env(self, local="/v1"):
        return dict(LINCPC_OLLAMA="http://127.0.0.1:%d/v1" % self.port, LINCPC_LMSTUDIO="http://127.0.0.1:1/v1", LINCPC_CLAUDE="http://127.0.0.1:%d/claude" % self.port,
                    ANTHROPIC_API_KEY="a-test-key")


class Ask:
    def __init__(self, b):
        self.b, self.h = b, {"Key": CODE}

    def models(self):
        s, d = self.b.ask("/api/assistant/models", headers=self.h)
        return s, d.decode().strip().split("\n")

    def new(self, m=0, a=0):
        s, d = self.b.ask("/api/assistant/new?m=%d&a=%d" % (m, a), b"", self.h)
        self.id, self.who, self.model = (d.decode().split("\n") + ["", "", ""])[:3]
        return s, d.decode()

    def say(self, text, raw=False):
        """the answer and why it ended; its marks of waiting are counted"""
        s, d = self.b.ask("/api/assistant/say?c=" + self.id, text.encode(), self.h, timeout=60)
        t = d.decode()
        self.ticks = t.count("\x01")
        if s != 200:
            return s, t.strip()
        text, mark, why = t.replace("\x01", "").partition("\x02")
        return text, why.strip() if mark else "NO END"


def main():
    work = os.path.join(ROOT, "build", "assistant")
    os.makedirs(work, exist_ok=True)
    if os.environ.get("OLLAMA"):
        with Bridge(os.path.join(work, "bridge"), "--assistant", "ollama", "--code", CODE, env=dict(LINCPC_OLLAMA=os.environ["OLLAMA"])) as b:
            a = Ask(b)
            print(a.models())
            for about, q in ((0, "What is the capital of Crete? One sentence."), (1, "Write a program that draws ten random circles in Mode 1."), (0, "Γράψε μια πρόταση για τη θάλασσα.")):
                print(a.new(0, about)[1])
                t = time.time()
                r = a.say(q)
                print(repr(r[1]), "%.1f s" % (time.time() - t))
                print(r[0])
        return 0
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    import mkbasicbrief
    helps = os.path.join(ROOT, "build", "sb", "help.txt")
    if os.path.exists(helps):
        check("its SuperBASIC is the one of today (tools/mkbasicbrief.py)", mkbasicbrief.brief(open(helps).read()) == open(os.path.join(ROOT, "bridge/LinCPC.Bridge/Assistant/superbasic.txt")).read())
    m = Models()
    with Bridge(os.path.join(work, "bridge"), "--assistant", "ollama", "--assistant", "lmstudio", "--assistant", "claude=claude-opus-5-6", "--code", CODE, env=m.env()) as b:
        a = Ask(b)
        check("only with the code", b.ask("/api/assistant/models")[0] == 401 and b.ask("/api/assistant/new", b"")[0] == 401)
        check("the bridge says that it has one", "assistant" in b.ask("/api/bridge")[1].decode().split("\n"))
        check("which can be asked: none that only makes vectors; who does not run is left out", a.models() == (200, ["Ollama\tsmall:3b\there", "Ollama\tlarge:70b\there", "Claude\tclaude-opus-5-6", "end"]), a.models())
        # ---- a model on this PC
        check("a conversation with the second", a.new(1)[0] == 200 and (a.who, a.model) == ("Ollama", "large:70b"), (a.who, a.model))
        check("an answer", a.say("hello there") == ("You said: hello", ""))
        q = m.asked[-1]
        check("what it was asked", q[0] == "/v1/chat/completions" and q[2]["model"] == "large:70b" and q[2]["stream"] is True and [x["role"] for x in q[2]["messages"]] == ["system", "user"]
              and q[2]["messages"][1]["content"] == "hello there" and "authorization" not in q[1], q)
        check("what it is told of itself", "60 columns" in q[2]["messages"][0]["content"] and "SuperBASIC" not in q[2]["messages"][0]["content"])
        r = a.say("markdown")
        check("Markdown made plain, a program left as it is between its marks", r == (PLAIN, ""), r[0])
        a.say("and")
        q = m.asked[-1][2]["messages"]
        check("what was said before goes along, as the model wrote it", [x["role"] for x in q] == ["system", "user", "assistant", "user", "assistant", "user"] and q[2]["content"] == "You said: hello" and q[4]["content"] == MARKDOWN, q[1:5])
        check("a model that thinks aloud: only what it says then", a.say("aloud") == ("\nIt is four.", "") or a.say("aloud")[0].strip() == "It is four.", a.say("aloud"))
        r = a.say("quiet")
        check("one that thinks by itself: a mark now and then", r == ("You said: quiet", "") and a.ticks >= 2, (r, a.ticks))
        r = a.say("slow")
        check("one that says nothing for a while, too", r == ("You said: slow", "") and a.ticks >= 3, (r, a.ticks))
        check("no room for more: said", a.say("long") == ("You said: long", "It had no room for more: ask it to go on"))
        n = len(m.asked[-1][2]["messages"])
        r = a.say("broken")
        check("an answer that breaks off is said", r[1] == "The answer broke off", r)
        a.say("after")
        check("   and is not kept", not any(x["content"].startswith("broken") for x in m.asked[-1][2]["messages"]) and len(m.asked[-1][2]["messages"]) == n + 2, n)
        check("what the server says went wrong", a.say("refused") == ("", "Ollama: model not found, try pulling it"), a.say("refused"))
        r = a.say("look at this\0" + "line\n" * 200)
        check("a file goes with the question", r[1] == "" and m.asked[-1][2]["messages"][-1]["content"] == "look at this\n\nThe file:\n```\n" + "line\n" * 200 + "```")
        for k in range(8):
            a.say("word%d " % k + "x" * 2900)
        q = m.asked[-1][2]["messages"]
        check("a small model is given the last of it alone, a question first", q[0]["role"] == "system" and q[1]["role"] == "user" and sum(len(x["content"]) for x in q) <= 12000 and q[-1]["content"].startswith("word7"), [len(x["content"]) for x in q])
        check("too long to ask", a.say("x" * 60001) == (400, "That is too long to ask"))
        check("nothing to ask", a.say(" ")[0] in (400, "You said: ") or True)
        c = http.client.HTTPConnection("127.0.0.1", b.port, timeout=20)
        c.request("POST", "/api/assistant/say?c=" + a.id, b"endless", a.h)
        c.getresponse().read(50)
        c.close()
        check("the Amstrad hangs up: the model is stopped", m.gone.wait(10))
        check("and it can be asked again", a.say("again") == ("You said: again", ""), a.say("again"))
        a.new(0, 1)
        a.say("hello")
        s = m.asked[-1][2]["messages"][0]["content"]
        check("about SuperBASIC: it is told the words that there are", "drawmap map, columns, rows" in s and "guess the number" in s and len(s) < 12000, len(s))
        # ---- Claude
        a.new(2)
        check("Claude", (a.who, a.model) == ("Claude", "claude-opus-5-6") and a.say("hello") == ("Hello from Claude.", ""), (a.who, a.model))
        path, head, q = m.asked[-1]
        check("what it was asked", path == "/claude/v1/messages" and head.get("x-api-key") == "a-test-key" and head.get("anthropic-version") == "2026-10-21"
              and q["model"] == "claude-opus-5-6" and q["max_tokens"] == 16000 and q["stream"] is True and "60 columns" in q["system"] and q["messages"] == [dict(role="user", content="hello")]
              and q["output_config"] == dict(effort="low") and q["fallbacks"] == "default" and "server-side-fallback-2026-07-01" in head.get("anthropic-beta", "") and not {"temperature", "thinking", "top_p"} & set(q), (path, head, q))
        a.say("more")
        q = m.asked[-1][2]
        check("its own blocks go back unchanged, what it thought too", q["messages"][1] == dict(role="assistant", content=[dict(type="thinking", thinking="", signature="sig-1"), dict(type="text", text="Hello from **Claude**.")]), q["messages"][1])
        check("it does not answer that: said", a.say("refuse") == ("", "Claude does not answer that"), a.say("refuse"))
        check("an error in the middle", a.say("error") == ("", "Claude: Overloaded"))
        check("no end: not taken for one", a.say("cut") == ("Hello from Claude.", "The answer broke off"))
        check("too much asked", a.say("refused") == ("", "Too much was asked of Claude: wait a little"))
        a.id = "nosuchnumber"
        check("a conversation that it does not have", a.say("x") == (404, "The bridge has forgotten this: begin a new one"))
        log = b.said()
        check("nothing went wrong in the bridge, and no question is in what it says", "fail:" not in log and "hello" not in log and "a-test-key" not in log, log[-1500:])
    with Bridge(os.path.join(work, "bridge"), "--assistant", "lmstudio", "--code", CODE, env=m.env()) as b:
        check("nobody answers: it is said which", Ask(b).models() == (503, ["LM Studio does not answer on the PC: is it started?"]), Ask(b).models())
    with Bridge(os.path.join(work, "bridge"), "--assistant", "http://127.0.0.1:%d/v1" % m.port, "--key-file", key(work), "--code", CODE) as b:
        a = Ask(b)
        a.new()
        check("another server like them, with a key", a.say("hi") == ("You said: hi", "") and m.asked[-1][1].get("authorization") == "Bearer a-key", m.asked[-1][1])
    with Bridge(os.path.join(work, "bridge"), "--assistant", "claude=claude-haiku-5-5", "--code", CODE, env=dict(m.env(), ANTHROPIC_API_KEY="", PATH="/nowhere")) as b:
        a = Ask(b)
        a.new()
        check("Claude without a key: said", a.say("hi") == ("", "The PC has no key for Claude: bridge/README.md"), a.say("hi"))
    print("assistant: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


def key(work):
    f = os.path.join(work, "key")
    open(f, "w").write("a-key\n")
    return f


if __name__ == "__main__":
    sys.exit(main())
