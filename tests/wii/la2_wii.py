# Wii test harness for dolphin-felk-riftwii (Dolphin with Python scripting).
# tests/wii/run.sh starts Dolphin with this script; it drives the emulated Wii Remote
# (IR pointer and buttons), reads the game's state from memory through the ELF's symbols
# and dumps frames as PPM screenshots. Results go to $LA2_OUT/result.txt, ending in DONE.
import os
from dolphin import registers, event, controller, memory

OUT = os.environ.get("LA2_OUT", "/tmp/la2-wii")
SYMS = {}
with open(os.path.join(OUT, "syms.txt")) as f:
    for line in f:
        name, addr = line.split()
        SYMS[name] = int(addr, 16)

STEAM, DUST, ENERGY = (
    int(os.environ.get(k, d)) for k, d in (("LA2_STEAM", "4"), ("LA2_DUST", "-1"), ("LA2_ENERGY", "-1"))
)
results = []
frame_no = 0
want_shot = None


def log(s):
    with open(os.path.join(OUT, "result.txt"), "a") as f:
        f.write(s + "\n")


def check(name, ok, detail=""):
    results.append(ok)
    log("%s %s %s" % ("PASS" if ok else "FAIL", name, detail))


def save_fb(name):
    """The last picture the game put on screen: main.c keeps a 640 x 480 copy of each frame buffer's
    contents (0x00RRGGBB words) in shown[2]; fbi is the one to draw next, so fbi ^ 1 is on screen."""
    base = SYMS["shown"] + (memory.read_u32(SYMS["fbi"]) ^ 1) * 640 * 480 * 4
    px = bytearray(640 * 480 * 3)
    for i in range(640 * 480):
        c = memory.read_u32(base + i * 4)
        px[i * 3] = (c >> 16) & 255
        px[i * 3 + 1] = (c >> 8) & 255
        px[i * 3 + 2] = c & 255
    with open(os.path.join(OUT, name + ".ppm"), "wb") as f:
        f.write(b"P6\n640 480\n255\n")
        f.write(bytes(px))


def u32(name, idx=0):
    return memory.read_u32(SYMS[name] + idx * 4)


def u8(name, idx=0):
    return memory.read_u8(SYMS[name] + idx)


def ndisc():
    return sum(u8("disc_", i) for i in range(int(os.environ.get("LA2_NEL", "720"))))


# pointer position in the game's 640 x 480 screen; calibrate() measures how Dolphin's
# pointer coordinates (-1..1) land on it through libwiiinput's IR mapping
px, py = 320.0, 240.0
cal = [320.0, 320.0, 240.0, -240.0]  # game x = cal[0] + cal[1] * nx, game y = cal[2] + cal[3] * ny


def to_norm(x, y):
    return (x - cal[0]) / cal[1], (y - cal[2]) / cal[3]


async def frames(n, **buttons):
    for _ in range(n):
        nx, ny = to_norm(px, py)
        controller.set_wiimote_pointer(0, nx, ny)
        controller.set_wiimote_buttons(0, buttons)
        await event.frameadvance()


async def move(x, y, n=20, **buttons):
    global px, py
    x0, y0 = px, py
    for i in range(1, n + 1):
        px = x0 + (x - x0) * i / n
        py = y0 + (y - y0) * i / n
        await frames(1, **buttons)


async def tap(button, settle=10):
    await frames(3, **{button: True})
    await frames(settle)


async def shot(name):
    await frames(2)
    save_fb(name)


async def calibrate():
    """Holds the pointer at two raw positions and reads where the game's cursor ends up."""
    pts = []
    for nx, ny in ((-0.5, 0.4), (0.5, -0.4)):
        for _ in range(40):
            controller.set_wiimote_pointer(0, nx, ny)
            controller.set_wiimote_buttons(0, {})
            await event.frameadvance()
        pts.append((nx, ny, memory.read_f32(SYMS["cursorX"]), memory.read_f32(SYMS["cursorY"])))
    (x0, y0, gx0, gy0), (x1, y1, gx1, gy1) = pts
    cal[1] = (gx1 - gx0) / (x1 - x0)
    cal[0] = gx0 - cal[1] * x0
    cal[3] = (gy1 - gy0) / (y1 - y0)
    cal[2] = gy0 - cal[3] * y0
    log("INFO pointer calibration x=%.1f%+.1f*nx y=%.1f%+.1f*ny" % tuple(cal))


async def main():
    await frames(int(os.environ.get("LA2_BOOT_FRAMES", "300")))
    f0 = u32("fbi")
    await frames(5)
    log(
        f"INFO after boot: nitems={u32('nitems')} fbi {f0}->{u32('fbi')} cursor=({memory.read_f32(SYMS['cursorX'])}, {memory.read_f32(SYMS['cursorY'])})"
    )
    await shot("00_boot")
    if u32("nitems") == 0:
        # the game has not started: return addresses up the stack of whatever thread is running, a few
        # times over (resolve them with powerpc-eabi-addr2line -f -e <elf>)
        for k in range(6):
            sp, chain = registers.read_gpr(1), []
            for _ in range(16):
                if not 0x80000000 <= sp < 0x81800000:
                    break
                chain.append(f"{memory.read_u32(sp + 4):08x}")
                sp = memory.read_u32(sp)
            log("INFO stack " + " ".join(chain))
            await frames(7)
    await calibrate()
    check("the Wii Remote pointer moves the cursor", abs(cal[1]) > 100 and abs(cal[3]) > 100)
    await move(200, 250, 10)
    await frames(30)
    await shot("01_start")
    check("boots with the four starting elements on the table", u32("nitems") == 4, "nitems=%d" % u32("nitems"))
    check("starts with the four starting elements discovered", ndisc() == 4, "ndisc=%d" % ndisc())

    # Wii Remote pointer + A: drag water (160,150) onto fire (340,150)
    await move(160, 150, 15)
    await frames(5)
    await move(340, 150, 25, A=True)
    await frames(3)
    await frames(40)
    await shot("02_discovery")
    check("dragging water onto fire discovers steam", u8("disc_", STEAM) == 1, "steam=%d" % u8("disc_", STEAM))
    await tap("A", 30)

    # earth (160,320) onto air (340,320): dust
    await move(160, 320, 15)
    await frames(5)
    await move(330, 318, 25, A=True)
    await frames(40)
    await shot("03_second")
    check("a second combination is discovered", ndisc() == 6, "ndisc=%d" % ndisc())
    await tap("A", 30)

    # 1 = hint, + = menu open / close
    await move(250, 400, 10)
    await tap("One", 20)
    await shot("04_hint")
    await tap("Plus", 15)
    await shot("05_menu")
    check("+ opens the menu", u32("menuOpen") == 1, "menuOpen=%d" % u32("menuOpen"))
    await tap("Plus", 15)
    check("+ closes the menu", u32("menuOpen") == 0, "menuOpen=%d" % u32("menuOpen"))

    # D-pad down scrolls the element list
    await frames(40, Down=True)
    await frames(10)
    await shot("06_scrolled")

    # B removes the element under the pointer
    n0 = u32("nitems")
    await move(340, 150, 15)
    await frames(5)
    await tap("B", 20)
    check("B removes the element under the pointer", u32("nitems") == n0 - 1, "nitems %d -> %d" % (n0, u32("nitems")))

    # - clears the table
    await tap("Minus", 30)
    await shot("07_cleared")
    check("- clears the table", u32("nitems") == 0, "nitems=%d" % u32("nitems"))

    # HOME exits: the game leaves its loop and Dolphin stops with it (run.sh checks that)
    log("SUMMARY %d/%d passed" % (sum(results), len(results)))
    log("HOME")
    await frames(3, Home=True)
    for _ in range(30):
        if u32("quit") == 1:
            break
        await frames(1)
    check("HOME exits the game", u32("quit") == 1, "quit=%d" % u32("quit"))
    log("DONE")
    while True:
        await event.frameadvance()


await main()
