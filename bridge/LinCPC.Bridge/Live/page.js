// What the bridge has done in a page that it keeps open for an Amstrad (LiveTab.cs, plan item 241). It runs in a world of its
// own beside the page's programs: they share the page, not their variables, so the page cannot change what this does.
(() => {
    if (globalThis.lincpc)
        return;
    const things = new Map();           // number -> what can be pressed, filled in, seen
    let last = performance.now(), changes = 0;
    let used = null;                    // what was pressed or filled in last, and how to find it if the page makes it anew

    new MutationObserver(all => {
        last = performance.now();
        changes += all.length;
    }).observe(document, { childList: true, subtree: true, characterData: true });

    const esc = s => s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;");
    const one = s => String(s || "").replace(/\s+/g, " ").trim();
    const skip = new Set(["SCRIPT", "STYLE", "NOSCRIPT", "TEMPLATE", "HEAD", "LINK", "META", "OBJECT", "EMBED", "VIDEO", "AUDIO", "MATH", "DATALIST", "MAP", "PORTAL"]);
    const text = new Set(["text", "search", "url", "email", "tel", "number", "date", "time", "datetime-local", "month", "week", ""]);
    const roles = new Set(["button", "tab", "menuitem", "menuitemcheckbox", "menuitemradio", "checkbox", "radio", "switch", "option", "link", "treeitem"]);
    const native = "a[href], button, input, select, textarea, [role=button], [role=tab], [role=checkbox], [role=link]";

    const inner = e => e.shadowRoot ? e.shadowRoot.childNodes : e.tagName === "SLOT" && e.assignedNodes().length ? e.assignedNodes() : e.childNodes;

    function name(e) {                  // what stands on it, or what it is called
        const by = e.getAttribute("aria-labelledby");
        return one(e.innerText) || one(e.getAttribute("aria-label")) || by && one(by.split(/\s+/).map(i => document.getElementById(i)?.textContent).join(" "))
            || one(e.getAttribute("title")) || one(e.querySelector("img[alt]")?.alt) || one(e.querySelector("svg title")?.textContent) || one(e.value);
    }

    // does its label stand in the page? (Some are there for those who see: an emblem, or hidden)
    const told = e => [...(e.labels || [])].some(l => l.getClientRects().length && !l.closest("[aria-hidden=true]") && one(l.innerText));

    function label(e) {                 // of a field: its label, if it does not stand in the page already
        return one(e.getAttribute("aria-label")) || (told(e) ? "" : one(e.placeholder) || one(e.getAttribute("data-placeholder")) || one(e.title) || one(e.labels?.[0]?.textContent));
    }

    // a program's text with its lines, which are ends of lines, <br> or blocks, and in some pages two of these
    function code(e) {
        let s = "";
        const line = () => s && !s.endsWith("\n") && (s += "\n");
        (function walk(e) {
            for (const n of inner(e)) {
                if (n.nodeType === 3)
                    s += n.data;
                if (n.nodeType !== 1 || skip.has(n.tagName) || n.tagName === "BUTTON" || n.getAttribute("aria-hidden") === "true")
                    continue;
                if (n.tagName === "BR") {
                    s += "\n";
                    continue;
                }
                const how = getComputedStyle(n).display, block = !/^(inline|contents|none|table-cell|ruby)/.test(how);
                if (how === "none")
                    continue;
                if (block)
                    line();
                walk(n);
                if (block)
                    line();
            }
        })(e);
        return s.replace(/\s+$/, "");
    }

    // a picture in pieces that lie side by side, as maps are: the box that shows them; null: these are pictures each
    function pieces(e) {
        const all = [...e.children];
        if (all.length < 4 || all.length > 400 || !all.every(c => c.tagName === "IMG" && getComputedStyle(c).position === "absolute"))
            return null;
        const r = all.map(c => c.getBoundingClientRect()), near = (a, b) => Math.abs(a - b) < 2;
        if (r[0].width < 32 || r.filter(a => r.some(b => near(a.top, b.top) && near(a.right, b.left) || near(a.left, b.left) && near(a.bottom, b.top))).length < all.length / 3)
            return null;
        for (let p = e; p && p !== document.body && p !== document.documentElement; p = p.parentElement)
            if (p.clientWidth >= 100 && p.clientHeight >= 60 && getComputedStyle(p).overflow !== "visible")
                return p;
        return null;
    }

    const secret = e => e.type === "password" || /\bcc-/.test(e.autocomplete || "");

    function use(e) {
        used = { e, tag: e.tagName, name: name(e), at: [...document.querySelectorAll(e.tagName)].indexOf(e) };
    }

    function again() {                  // that thing as it is in the page now
        if (!used || used.e.isConnected)
            return used?.e;
        const all = [...document.querySelectorAll(used.tag)].map((e, i) => [e, Math.abs(i - used.at)]).filter(([e]) => name(e) === used.name);
        return all.sort(([, a], [, b]) => a - b)[0]?.[0];
    }

    // The page as HTML of a few tags, with only the attributes that the bridge reads (PageText.cs): what can be pressed is
    // <a act=NUMBER>, a field <input field=NUMBER>, a drawing <img see=NUMBER>, the numbers from `next` on
    function snapshot(next, most, root) {
        const out = [], dialogs = [], maps = new Set(), place = again();
        let size = 0, drawings = 0;
        const now = { to: out };
        const put = s => {
            size += s.length;
            now.to.push(s);
        };
        const add = e => (things.set(next, e), next++);
        const here = e => e === place ? " here" : "";        // (where Web stays: PageText.cs)
        const act = (e, s, kind) => put(`<a act="${add(e)}" kind="${kind}"${here(e)}>${esc(s.length > 200 ? s.slice(0, 200) + "..." : s)}</a> `);

        function field(e) {
            const kind = (e.type || "").toLowerCase();
            if (e.disabled || e.readOnly)
                return void put(` ${esc(one(e.value))} `);
            if (e.tagName === "SELECT") {
                const at = [...e.selectedOptions].map(o => one(o.label)).join(", ");
                return act(e, (label(e) ? label(e) + ": " : "") + (at || "choose"), "choose");
            }
            if (e.tagName === "INPUT") {
                if (kind === "hidden" || kind === "file")
                    return;
                if (kind === "checkbox" || kind === "radio")
                    return act(e, (kind === "radio" ? e.checked ? "(o)" : "( )" : e.checked ? "[x]" : "[ ]") + (told(e) ? "" : " " + label(e)), "press");
                if (kind === "submit" || kind === "button" || kind === "image" || kind === "reset")
                    return act(e, e.value || e.alt || (kind === "submit" ? "Send" : name(e) || "Button"), "button");
                if (secret(e))
                    return void put(" (a password: none is sent from here) ");
                if (!text.has(kind) && kind !== "range" && kind !== "color")
                    return;
            }
            const value = e.isContentEditable && e.value === undefined ? e.innerText : e.value;
            const l = label(e);
            put(` ${l ? esc(l) + ": " : ""}<input field="${add(e)}"${here(e)} value="${esc(one(value).slice(0, 300))}"> `);
        }

        function walk(n, pointer) {
            if (size > most)
                return;
            if (n.nodeType === 3) {
                const p = n.parentElement;
                if (n.data.trim() && (!p || getComputedStyle(p).visibility === "visible"))
                    put(esc(n.data));
                else if (n.data)
                    put(" ");
                return;
            }
            if (n.nodeType !== 1 || skip.has(n.tagName))
                return;
            const e = n, tag = e.tagName.toLowerCase(), css = getComputedStyle(e);
            if (css.display === "none" || e.getAttribute("aria-hidden") === "true" && !["img", "a", "button"].includes(tag))
                return;
            const seen = css.visibility === "visible";
            if (now.to === out && e !== root && seen && (tag === "dialog" || e.getAttribute("role") === "dialog" || e.getAttribute("role") === "alertdialog" || e.getAttribute("aria-modal") === "true")) {
                now.to = [];            // (what lies over the page stands before it)
                children(e, pointer);
                if (now.to.join("").replace(/<[^>]*>/g, "").trim())
                    dialogs.push(now.to.join(""));
                now.to = out;
                return;
            }
            if (tag === "svg") {
                const t = seen && one(e.querySelector("title")?.textContent || e.getAttribute("aria-label"));
                return void (t && put(` ${esc(t)} `));
            }
            if (tag === "canvas") {
                drawing(e, one(e.getAttribute("aria-label")) || "drawing");
                return;
            }
            if (tag === "iframe" || tag === "frame") {
                let d = null;
                try {
                    d = e.contentDocument;
                } catch { }
                if (!seen || e.clientHeight < 20)
                    return;
                put("<div>");
                if (d?.body)
                    children(d.body, false);
                else if (e.clientWidth >= 400 && e.clientHeight >= 200 && /^https?:/i.test(e.src))      // (another site's: by its address)
                    put(`<a href="${esc(e.src)}">[Frame: ${esc(one(e.title) || new URL(e.src).hostname)}]</a>`);
                put("</div>");
                return;
            }
            if (tag === "img") {
                const r = e.getBoundingClientRect(), src = e.currentSrc || e.src || "";
                if (/^(data|blob):/i.test(src))
                    drawing(e, one(e.alt) || "picture");
                else if (seen && (r.width >= 24 && r.height >= 24 || !e.complete))
                    put(`<img src="${esc(src)}" alt="${esc(one(e.alt))}">`);
                return;
            }
            if (tag === "br" || tag === "hr")
                return void put(`<${tag}>`);
            if (seen && (tag === "input" || tag === "select" || tag === "textarea" || e.isContentEditable && !e.parentElement?.isContentEditable || e.getAttribute("role") === "textbox" && e.isContentEditable))
                return field(e);
            if (tag === "pre")
                return void put(`<pre>${esc(code(e))}</pre>`);
            if (tag === "summary") {
                put("<div>");
                act(e, (e.parentElement?.open ? "- " : "+ ") + name(e), "press");
                return void put("</div>");
            }
            const map = tag === "div" && e.firstElementChild?.tagName === "IMG" && pieces(e);
            if (map) {
                if (!maps.has(map))
                    drawing(map, one(map.getAttribute("aria-label")) || "map");
                return void maps.add(map);
            }
            let pressed = false;
            if (seen && !e.disabled && e.getAttribute("aria-disabled") !== "true") {
                const href = tag === "a" ? e.getAttribute("href") : null, role = e.getAttribute("role");
                if (tag === "a" && href && !/^\s*(#|javascript:)/i.test(href)) {
                    if (/^https?:/i.test(e.protocol) && !(e.origin === location.origin && e.pathname === location.pathname && e.search === location.search && e.hash)) {
                        put(`<a href="${esc(e.href)}">`);
                        children(e, true);
                        return void put("</a>");
                    }
                    if (!/^https?:$/i.test(e.protocol))
                        return children(e, pointer);    // (mailto: and its like: words)
                    pressed = true;     // (a place of the program's own, #/...)
                } else if (tag === "a" && href != null)
                    pressed = !(href.length > 1 && href[0] === "#" && document.getElementById(decodeURIComponent(href.slice(1))));
                else if (tag === "label")       // (of a box that is drawn another way)
                    pressed = /^(checkbox|radio)$/.test(e.control?.type) && !e.control.getClientRects().length;
                else if (!/^(table|tbody|thead|tfoot|body|html)$/.test(tag))
                    pressed = tag === "button" || roles.has(role) || e.hasAttribute("onclick") || css.cursor === "pointer" && !pointer;
            }
            if (pressed) {
                const s = name(e), more = e.querySelector(native), box = role(e), row = tag === "tr";
                const press = (s, kind) => {
                    put(row ? "<td>" : "");
                    act(e, s, kind);
                    put(row ? "</td>" : "");
                };
                if (more && tag !== "label" || s.length > 160 && tag !== "button")      // (a whole card: what is in it, and it)
                    return wrap(tag, e, css, () => {
                        children(e, true);
                        if (!more || s.length < 600 && (e.hasAttribute("onclick") || roles.has(e.getAttribute("role"))))
                            press("Open", "button");
                    });
                if (s || box)
                    wrap(tag, e, css, () => press(box + (s || "Button"), box || tag === "a" || row ? "press" : "button"));
                return;
            }
            wrap(tag, e, css, () => children(e, pointer || css.cursor === "pointer"));
        }

        function drawing(e, alt) {
            const r = e.getBoundingClientRect();
            if (getComputedStyle(e).visibility === "visible" && r.width >= 40 && r.height >= 30 && ++drawings < 9)
                put(`<p><img see="${add(e)}" alt="${esc(alt)}"></p>`);
        }

        const role = e => {             // is it chosen?
            if (e.tagName === "LABEL")
                return e.control.type === "radio" ? e.control.checked ? "(o) " : "( ) " : e.control.checked ? "[x] " : "[ ] ";
            const r = e.getAttribute("role"), on = e.getAttribute("aria-checked") === "true" || e.getAttribute("aria-selected") === "true" || e.getAttribute("aria-pressed") === "true";
            return r === "checkbox" || r === "switch" || r === "menuitemcheckbox" ? on ? "[x] " : "[ ] " : r === "radio" || r === "menuitemradio" ? on ? "(o) " : "( ) " : on ? "* " : "";
        };
        const plain = /^(p|h[1-6]|ul|ol|li|dl|dt|dd|table|thead|tbody|tfoot|tr|td|th|caption|blockquote|figure|figcaption|article|main|section|nav|aside|header|footer|address|sup|details|center)$/;

        function wrap(tag, e, css, inside) {        // the tags that say how it stands; a line for whatever begins one
            const t = plain.test(tag) ? tag : css.display.startsWith("inline") || css.display === "contents" ? null : "div";
            let s = "<" + t;
            for (const a of ["id", "class", "role", "itemprop"]) {
                const v = t && e.getAttribute(a);
                if (v && v.length < 200)
                    s += ` ${a}="${esc(v)}"`;
            }
            if (t)
                put(s + ">");
            inside();
            if (t)
                put(`</${t}>`);
        }

        function children(e, pointer) {
            const folded = e.tagName === "DETAILS" && !e.open;
            if (getComputedStyle(e).contentVisibility !== "hidden")
                for (const c of inner(e))
                    if (!folded || c.tagName === "SUMMARY")
                        walk(c, pointer);
        }

        walk(root, false);
        const d = document.scrollingElement || document.documentElement;
        return {
            html: out.join(""), dialogs, next, title: document.title, at: location.href, about: document.querySelector("meta[name=description]")?.content || "",
            below: d.scrollHeight - d.scrollTop - innerHeight > 200, cut: size > most, part: root !== document.body
        };
    }

    globalThis.lincpc = {
        quiet: () => ({ dom: performance.now() - last, ready: document.readyState, changes }),
        // the number for a link to that address, null: there is none (a program may want to do itself what it leads to)
        link: (next, to) => {
            const e = [...document.links].find(a => a.href === to && a.getClientRects().length && !a.download);
            if (!e)
                return null;
            e.removeAttribute("target");
            things.set(next, e);
            return next;                // (Web comes to a new page from it: it is not stayed at)
        },
        snapshot: (next, most, part) => {
            const root = part && things.get(part)?.isConnected ? things.get(part).closest("form, fieldset, [role=dialog], dialog") : null;
            return document.body ? snapshot(next, most, root || document.body) : null;
        },
        // where to press number n: x and y, or that it was done here; null: it is not there any more
        press: n => {
            const e = things.get(n);
            if (!e?.isConnected)
                return null;
            use(e);
            e.scrollIntoView({ block: "center", behavior: "instant" });
            const r = e.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
            let hit = document.elementFromPoint(x, y);
            while (hit?.shadowRoot?.elementFromPoint(x, y) && hit.shadowRoot.elementFromPoint(x, y) !== hit)
                hit = hit.shadowRoot.elementFromPoint(x, y);
            if (e.ownerDocument === document && r.width && r.height && hit && (e.contains(hit) || hit.contains(e) && hit.closest("label")))
                return { x, y };
            e.click();
            return { done: true };
        },
        // a field: ready to be typed into (true), or its value is set already (false). null: not there
        fill: (n, value) => {
            const e = things.get(n);
            if (!e?.isConnected || secret(e))
                return null;
            use(e);
            e.scrollIntoView({ block: "center", behavior: "instant" });
            e.focus();
            const kind = (e.type || "").toLowerCase();
            if (e.tagName === "INPUT" && !["text", "search", "url", "email", "tel", "number", ""].includes(kind)) {
                Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value").set.call(e, value);
                e.dispatchEvent(new Event("input", { bubbles: true }));
                e.dispatchEvent(new Event("change", { bubbles: true }));
                return { type: false, enter: false };
            }
            if (e.select)
                e.select();
            else
                getSelection().selectAllChildren(e);
            const others = e.form ? [...e.form.elements].filter(o => o !== e && (o.tagName === "TEXTAREA" || o.tagName === "SELECT" || o.tagName === "INPUT" && (text.has(o.type) || o.type === "password" || o.type === "checkbox" || o.type === "radio"))
                && o.getClientRects().length) : [];
            return { type: true, enter: e.tagName === "INPUT" && !others.length };
        },
        filled: n => {                  // (a program that listens for the change hears of it when the field is left)
            const e = things.get(n);
            e?.dispatchEvent(new Event("change", { bubbles: true }));
        },
        options: n => {
            const e = things.get(n);
            return e?.isConnected && e.tagName === "SELECT" ? { name: label(e) || one(e.labels?.[0]?.innerText), all: [...e.options].filter(o => !o.disabled).map(o => [o.index, one(o.label), o.selected]) } : null;
        },
        choose: (n, i) => {
            const e = things.get(n);
            if (!e?.isConnected || !e.options?.[i])
                return false;
            use(e);
            if (e.multiple)
                e.options[i].selected = !e.options[i].selected;
            else
                e.selectedIndex = i;
            e.dispatchEvent(new Event("input", { bubbles: true }));
            e.dispatchEvent(new Event("change", { bubbles: true }));
            return true;
        },
        forget: () => void (used = null),
        down: () => scrollTo({ top: (document.scrollingElement || document.documentElement).scrollHeight, behavior: "instant" }),
        top: () => scrollTo({ top: 0, behavior: "instant" }),
        box: n => {                     // (0: the whole page)
            const d = document.scrollingElement || document.documentElement, e = things.get(n);
            if (n === 0)
                return { x: 0, y: 0, width: innerWidth, height: Math.max(d.scrollHeight, innerHeight) };
            if (!e?.isConnected)
                return null;
            e.scrollIntoView({ block: "center", behavior: "instant" });
            const r = e.getBoundingClientRect();
            return { x: r.left + scrollX, y: r.top + scrollY, width: r.width, height: r.height };
        }
    };
})();
