// fuzz.cpp - the text of the editor (sdk/code/text.cpp) against a plain list of strings.
//
//      g++ -funsigned-char -O1 -I sdk/code -o fuzz tests/code/fuzz.cpp && ./fuzz [rounds] [seed]
//
// Random changes are made to both; every so often all lines are compared, the
// text is saved and the file compared, and now and then it is read back.
#include <string>
#include <vector>
#define class struct                    // (the test looks at the table, to say what it has exercised)
#include "code.h"
#undef class
#include "pf_linux.cpp"
#include "text.cpp"

static std::vector<std::string> model;
static unsigned long rng = 12345;

static unsigned rnd(unsigned n)
{
    rng = rng * 6364136223846793005UL + 1442695040888963407UL;
    return (unsigned)((rng >> 33) % n);
}

static std::string words(unsigned n)
{
    std::string s;
    while (s.size() < n)
        s += (char)(rnd(8) == 0 ? ' ' : 'a' + rnd(26));
    return s;
}

static int fail(const char *what, unsigned n)
{
    printf("FAIL: %s at line %u (lines %u / %zu, bytes %u, err %d)\n", what, n, text.lines, model.size(), text.bytes, text.err);
    return 1;
}

static int same(int backwards)
{
    unsigned total = 0;
    if (text.lines != model.size())
        return fail("the number of lines", 0);
    for (unsigned k = 0; k < model.size(); k++) {
        unsigned i = backwards ? model.size() - 1 - k : k;
        int len;
        char *p = text.line(i, &len);
        if ((unsigned)len != model[i].size() || memcmp(p, model[i].data(), len))
            return fail("a line differs", i);
        total += len + 1;
    }
    if (total != text.bytes)
        return fail("the number of bytes", 0);
    return 0;
}

static int saved(const char *path)
{
    std::string want, got;
    for (auto &l : model)
        want += l + "\n";
    if (text.save(path) < 0)
        return fail("save", 0);
    FILE *f = fopen(path, "rb");
    int c;
    while ((c = fgetc(f)) != EOF)
        got += (char)c;
    fclose(f);
    return got == want ? 0 : fail("the saved file differs", 0);
}

int main(int argc, char **argv)
{
    unsigned rounds = argc > 1 ? atoi(argv[1]) : 200000;
    char path[64];
    if (argc > 2)
        rng = atol(argv[2]);
    sprintf(path, "/tmp/codefuzz%d.txt", getpid());
    text.init();
    // a file to start from: tabs, carriage returns, a zero byte, too long a line, no end on the last one
    {
        FILE *f = fopen(path, "wb");
        std::string longline = words(700);
        fprintf(f, "one\r\n\ttwo\n a\tb\n%s\nzero", longline.c_str());
        fputc(0, f);
        fputs("byte\nlast", f);
        fclose(f);
        if (text.load(path) < 0)
            return fail("load", 0);
        model = {"one", "    two", " a  b", longline.substr(0, 255), longline.substr(255, 255), longline.substr(510), "zero byte", "last"};
        if (!text.broke || same(0))
            return fail("what the first file became", 0);
    }
    unsigned grow = 1, flushes = 0, full = 0, most = 0;
    int base = text.which;
    for (unsigned r = 0; r < rounds; r++) {
        unsigned n = rnd(model.size());
        if (rnd(40) == 0)                   // now and then work at one end or in one place
            n = rnd(2) ? 0 : model.size() - 1;
        unsigned op = rnd(100);
        if (text.bytes > 60000)
            grow = 0;
        else if (text.bytes < 20000)
            grow = 1;
        std::string &l = model[n];
        if (op < (grow ? 45u : 15u)) {      // characters into a line
            unsigned room = 255 - l.size();
            unsigned cnt = room ? 1 + rnd(room > 40 ? 40 : room) : 0;
            unsigned col = rnd(l.size() + 1);
            std::string s = words(cnt);
            if (cnt && text.insert(n, col, s.data(), cnt) < 0) {
                if (text.err == E_TOOBIG) { text.err = 0; continue; }
                return fail("insert", n);
            }
            l.insert(col, s);
        } else if (op < (grow ? 65u : 25u)) {   // a line is broken, and what is typed behind the break
            unsigned col = rnd(l.size() + 1);
            std::string s = "\n" + words(rnd(4) * 4);
            if (l.size() - col + s.size() - 1 > 255)
                continue;
            if (text.insert(n, col, s.data(), s.size()) < 0) {
                if (text.err == E_TOOBIG) { text.err = 0; continue; }
                return fail("break", n);
            }
            std::string rest = s.substr(1) + l.substr(col);
            l.erase(col);
            model.insert(model.begin() + n + 1, rest);
        } else if (op < (grow ? 75u : 45u)) {   // characters go
            if (l.empty())
                continue;
            unsigned col = rnd(l.size());
            unsigned cnt = 1 + rnd(l.size() - col);
            if (text.erase(n, col, cnt) < 0)
                return fail("erase", n);
            l.erase(col, cnt);
        } else if (op < (grow ? 85u : 70u)) {   // two lines become one
            if (n + 1 >= model.size() || l.size() + model[n + 1].size() > 255)
                continue;
            if (text.join(n) < 0)
                return fail("join", n);
            l += model[n + 1];
            model.erase(model.begin() + n + 1);
        } else if (op < (grow ? 92u : 97u)) {   // a line goes
            if (text.drop(n) < 0)
                return fail("drop", n);
            if (model.size() == 1)
                l.clear();
            else
                model.erase(model.begin() + n);
        } else {                            // several whole lines come in, as a paste does
            unsigned cnt = 1 + rnd(30);
            for (unsigned i = 0; i < cnt; i++) {
                std::string s = words(rnd(120)) + "\n";
                if (text.insert(n, 0, s.data(), s.size()) < 0) {
                    if (text.err == E_TOOBIG) { text.err = 0; break; }
                    return fail("paste", n);
                }
                model.insert(model.begin() + n, s.substr(0, s.size() - 1));
            }
        }
        if (text.err)
            return fail("an error of the system", n);
        if (text.which != base) {
            base = text.which;
            flushes++;
        }
        if ((unsigned)text.nblk > most)
            most = text.nblk;
        if (text.nblk == MAXB)
            full++;
        if (r % 5000 == 4999 || r + 1 == rounds) {
            if (same(r / 5000 & 1) || saved(path))
                return 1;
            if (rnd(4) == 0) {              // read it back: the same text from a new base file
                if (text.load(path) < 0 || same(0))
                    return fail("reading the saved file back", 0);
            }
        }
        if (rnd(3000) == 0) {               // everything goes, down to one line
            while (model.size() > 1) {
                unsigned k = rnd(model.size());
                if (text.drop(k) < 0)
                    return fail("drop all", k);
                model.erase(model.begin() + k);
            }
            if (same(0))
                return 1;
        }
    }
    text.done();
    unlink(path);
    printf("ok: %u changes, %zu lines and %u bytes at the end; the text was written out %u times, the table had %u blocks at most and was full %u times\n",
           rounds, model.size(), text.bytes, flushes, most, full);
    return 0;
}
