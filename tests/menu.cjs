// All Flash requests are intercepted locally. Read the installed movies
// in memory only. No Bethesda files are written into the workspace.
const { chromium } = require("playwright-core");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const build = path.resolve("build");

function stockMovies() {
    assert.ok(process.env.DATA, "Pass DATA=/path/to/Fallout 4/Data");
    const fd = fs.openSync(path.join(process.env.DATA, "Fallout4 - Interface.ba2"), "r");
    function read(pos, length) {
        const result = Buffer.alloc(length);
        assert.equal(fs.readSync(fd, result, 0, length, pos), length);
        return result;
    }
    try {
        const header = read(0, 24);
        assert.equal(header.toString("ascii", 0, 4), "BTDX");
        assert.equal(header.toString("ascii", 8, 12), "GNRL");
        const count = header.readUInt32LE(12);
        const entries = read(24, count * 36);
        let pos = Number(header.readBigUInt64LE(16));
        const movies = new Map();
        const names = ["messageboxmenu.swf","buttonbarmenu.swf","mainmenu.swf","main_loginhelper.swf","cursormenu.swf", "hudmenu.swf", "dialoguemenu.swf", "fonts_en.swf", "workshop_caravanmenu.swf"];
        for (let i = 0; i < count; i++) {
            const length = read(pos, 2).readUInt16LE();
            const name = read(pos + 2, length).toString().toLowerCase().replaceAll("\\", "/");
            pos += length + 2;
            if (!names.some(n => name === "interface/"+n) && !name.startsWith("interface/components/conditionclips/") &&
                name !== "interface/components/quest vault boys/act 1 quest/mq102_out of time.swf") continue;
            const start = Number(entries.readBigUInt64LE(i * 36 + 16));
            const packed = entries.readUInt32LE(i * 36 + 24);
            const size = entries.readUInt32LE(i * 36 + 28);
            const data = read(start, packed || size);
            const movie = packed ? require("node:zlib").inflateSync(data) : data;
            assert.equal(movie.length, size);
            movies.set(path.basename(name), movie);
        }
        for (const key of names) assert.ok(movies.has(key), key);
        return movies;
    } finally {
        fs.closeSync(fd);
    }
}

async function test() {
    const movies = stockMovies();
    const browser = await chromium.launch({
        executablePath: process.env.CHROMIUM || "/usr/bin/chromium-browser",
        headless: true, args: ["--enable-unsafe-swiftshader"]
    });
    try {
        const page = await browser.newPage({ viewport: { width: 1280, height: 720 } });
        const errors = [];
        let target, reset, wheelSample, box, scrolled, empty, picker, sample, panel, stock, wheel, editor = false, hud = false, dialogue = false;
        page.on("pageerror", e => errors.push(String(e)));
        page.on("console", msg => {
            const text = msg.text().split("color: ")[0];
            // Stock AS3 registers a zero-argument enterFrame handler. Ruffle
            // rejects the event parameter even with an untouched MessageBoxMenu.
            if (text.includes("Error #1063: Argument count mismatch on MessageBoxMenu/initDisableInputCounter(). Expected 0, got 1.")) return;
            if (text.includes("Reset ready")) reset = true;
            if (process.env.DEBUG_MOVIE && /error|exception|log_adapter/i.test(text)) console.log(text.slice(0,450));
            if (text.includes("%cERROR") || text.includes("Failed:")) errors.push(text);
            if (text.includes("HUD editor ready")) editor = true;
            if (text.includes("Empty scene ready")) empty = true;
            if (text.includes("Picker ready")) picker = true;
            if (text.includes("Sample ready")) sample = true;
            if (text.includes("Panel ready")) panel = true;
            if (text.includes("Stock ready")) stock = true;
            if (text.includes("Box ready")) box = true;
            if (text.includes("Scrolled ready")) scrolled = true;
            if (text.includes("Wheel sample ready")) wheelSample = true;
            if (text.includes("Wheel ready")) wheel = true;
            if (text.includes("HUD passed")) hud = true;
            const point = text.match(/click reply (\d+) (\d+)/);
            if (point) target = point.slice(1).map(Number);
            if (text.includes("Dialogue passed")) dialogue = true;
        });
        await page.route("**/*", route => {
            const file = path.basename(decodeURIComponent(new URL(route.request().url()).pathname));
            if (file === "index.html") return route.fulfill({ contentType: "text/html", body:
                '<style>body {margin:0}</style><script>window.RufflePlayer = { config: {autoplay:"on",logLevel:"info",unmuteOverlay:"hidden",backgroundColor:"#363f37",letterbox:"off"}};</script><script src="/ruffle.js"></script>' });
            const swf = movies.get(file.toLowerCase());
            if (swf) return route.fulfill({body: swf, contentType: "application/x-shockwave-flash"});
            const folder = file === "test.swf" ? build :
                path.dirname(require.resolve("@ruffle-rs/ruffle"));
            const src = path.join(folder,file);
            if (!fs.existsSync(src) || !fs.statSync(src).isFile()) return route.abort();
            return route.fulfill({ path: src, contentType: file.endsWith("wasm") ? "application/wasm" :
                file.endsWith("swf") ? "application/x-shockwave-flash" : "application/javascript" });
        });
        await page.goto("http://localhost/index.html");
        await page.evaluate(async () => {
            const player = window.RufflePlayer.newest().createPlayer();
            document.body.appendChild(player);
            player.style.width = "1280px";
            player.style.height = "720px";
            await player.ruffle().load({ url: "/test.swf" });
        });
        async function until(fn, reason) {
            for (let i=0; i<240 && !errors.length && !fn(); ++i) await page.waitForTimeout(50);
            assert.deepEqual(errors, []);
            assert.ok(fn(),reason);
        }
        await until(() => editor, "HUD editor");
        await page.screenshot({path:path.join(build,"editor.png")});
        await until(() => empty, "cursor over empty space");
        await page.screenshot({path:path.join(build,"cursor.png")});
        await until(() => sample, "Subtitle preview");
        await page.screenshot({path:path.join(build,"preview.png")});
        await until(() => panel, "moved panel with alternate HUD colour");
        await page.screenshot({path:path.join(build,"panel.png")});
        await until(() => stock, "Game HUD previews");
        await page.screenshot({path:path.join(build,"stock.png")});
        await until(() => box, "Dialogue sample");
        await page.screenshot({path:path.join(build,"box.png")});
        await until(() => picker, "stock settings and key hints");
        await page.screenshot({path:path.join(build,"picker.png")});
        await until(() => scrolled, "stock scrolling");
        await page.screenshot({path:path.join(build,"scrolled.png")});
        await until(() => reset, "stock reset prompt");
        await page.screenshot({path:path.join(build,"reset.png")});
        await until(() => wheelSample, "stock wheel preview");
        await page.screenshot({path:path.join(build,"wheelSample.png")});
        await until(() => wheel, "stock dialogue wheel");
        await page.screenshot({path:path.join(build,"wheel.png")});
        await until(() => hud && target, "HUD drag, save, cancel, reset, F3dialog drag");
        await page.screenshot({path:path.join(build,"dialogue.png")});
        await page.mouse.click(1224,22);
        await page.mouse.move(...target);
        await page.waitForTimeout(150);
        await page.mouse.click(...target);
        await until(() => dialogue,"F3dialog clicked row and confirmation");
        console.log("Stock previews, editing, persistence, wheel and list reply routing passed.");
    } finally {
        await browser.close();
    }
}
test().catch(err => { console.error(err); process.exitCode = 1; });
