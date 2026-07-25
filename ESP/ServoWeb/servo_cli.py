#!/usr/bin/env python3
"""ServoWeb CLI — control the ESP32 ServoWeb dashboard from the command line.

Examples
--------
    # Default host is 192.168.4.1 (ESP32 SoftAP IP)
    python servo_cli.py status
    python servo_cli.py move 3 135
    python servo_cli.py release 3
    python servo_cli.py release          # release all
    python servo_cli.py home             # all connected → 90°
    python servo_cli.py connect 5
    python servo_cli.py disconnect 5
    python servo_cli.py pose home        # home | zero | max
    python servo_cli.py watch 0.5        # live status, refresh every 0.5s
    python servo_cli.py sweep 3 0 180 30 # sweep ch3 from 0..180 in 30° steps

    # If the ESP32 is on your home WiFi, pass --host:
    python servo_cli.py --host 192.168.1.42 status

    # After editing index.html or style.css, regenerate the embedded
    # PROGMEM blocks in ServoWeb_ESP32.ino:
    python servo_cli.py update-assets

Requirements: Python 3.7+, no external dependencies (uses urllib).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import time
from urllib import error, parse, request

DEFAULT_HOST = "192.168.4.1"
TIMEOUT_S    = 3.0


# ============================================================== HTTP

def http_get(host: str, path: str, params: dict | None = None) -> dict:
    url = f"http://{host}{path}"
    if params:
        url += "?" + parse.urlencode(params)
    try:
        with request.urlopen(url, timeout=TIMEOUT_S) as r:
            return json.loads(r.read().decode())
    except error.URLError as e:
        die(f"cannot reach {host}: {e.reason}")
    except Exception as e:
        die(f"request failed: {e}")


def die(msg: str, code: int = 1) -> None:
    print(f"✗ {msg}", file=sys.stderr)
    sys.exit(code)


# ============================================================== Commands

def cmd_status(args) -> None:
    data = http_get(args.host, "/api/status")
    print()
    if data.get("ina_present"):
        print(f"  INA219:  ✓ present")
        print(f"  Current: {data.get('current_mA', 0):.1f} mA")
        print(f"  Voltage: {data.get('voltage_V', 0):.2f} V")
    else:
        print("  INA219:  — not detected (optional)")
    print()
    print("  Ch | Connected | Angle")
    print("  ---+-----------+------")
    for c in data["channels"]:
        mark = "YES" if c["connected"] else " no"
        print(f"   {c['ch']:>2} |    {mark}    | {c['angle']:>3}°")
    print()


def cmd_move(args) -> None:
    if not (0 <= args.angle <= 180):
        die("angle must be 0–180")
    if not (0 <= args.channel <= 15):
        die("channel must be 0–15")
    r = http_get(args.host, "/api/move", {"ch": args.channel, "angle": args.angle})
    if r.get("ok"):
        print(f"✓ ch{args.channel} → {args.angle}°")
    else:
        die(json.dumps(r))


def cmd_release(args) -> None:
    if args.channel is not None and not (0 <= args.channel <= 15):
        die("channel must be 0–15")
    params = {"ch": args.channel} if args.channel is not None else None
    r = http_get(args.host, "/api/release", params)
    target = f"ch{args.channel}" if args.channel is not None else "all channels"
    if r.get("ok"):
        print(f"✓ released {target}")
    else:
        die(json.dumps(r))


def cmd_home(args) -> None:
    r = http_get(args.host, "/api/home")
    if r.get("ok"):
        print("✓ all connected channels → 90°")


def _set_connect(host: str, ch: int, value: bool) -> None:
    if not (0 <= ch <= 15):
        die("channel must be 0–15")
    r = http_get(host, "/api/connect", {"ch": ch, "v": 1 if value else 0})
    if r.get("ok"):
        state = "connected" if value else "disconnected"
        print(f"✓ ch{ch} marked {state}")


def cmd_connect(args) -> None:
    _set_connect(args.host, args.channel, True)


def cmd_disconnect(args) -> None:
    _set_connect(args.host, args.channel, False)


POSES = {
    "home": [90] * 16,
    "zero": [0]  * 16,
    "max":  [180] * 16,
}


def cmd_pose(args) -> None:
    angles = POSES[args.name]
    data = http_get(args.host, "/api/status")
    moved = 0
    for c in data["channels"]:
        if c["connected"]:
            http_get(args.host, "/api/move", {"ch": c["ch"], "angle": angles[c["ch"]]})
            moved += 1
    print(f"✓ pose '{args.name}' → {moved} channel(s)")


def cmd_watch(args) -> None:
    if args.interval <= 0:
        die("interval must be > 0 seconds")
    try:
        while True:
            os.system("clear" if os.name == "posix" else "cls")
            print(f"ServoWeb @ {args.host}    Ctrl-C to exit    refresh: {args.interval}s")
            cmd_status(args)
            time.sleep(args.interval)
    except KeyboardInterrupt:
        print("\nstopped.")


def cmd_sweep(args) -> None:
    """Sweep one channel through a range of angles."""
    if not (0 <= args.channel <= 15):
        die("channel must be 0–15")
    if not (0 <= args.start <= 180) or not (0 <= args.end <= 180):
        die("start/end angles must be 0–180")
    start, end, step = args.start, args.end, abs(args.step) or 1
    if start > end:
        step = -step
    angles = list(range(start, end + (1 if step > 0 else -1), step))
    print(f"Sweeping ch{args.channel}: {angles[0]}° → {angles[-1]}° in {abs(step)}° steps")
    for a in angles:
        if 0 <= a <= 180:
            http_get(args.host, "/api/move", {"ch": args.channel, "angle": a})
            print(f"  → {a}°")
            time.sleep(args.dwell)
    print("done.")


# ============================================================== update-assets

HTML_BLOCK_RE = re.compile(
    r"(// === HTML_START ===.*?\n)(.*?)(// === HTML_END ===)",
    re.DOTALL,
)
CSS_BLOCK_RE = re.compile(
    r"(// === CSS_START ===.*?\n)(.*?)(// === CSS_END ===)",
    re.DOTALL,
)


def cmd_update_assets(args) -> None:
    """Read index.html / style.css and inject them into ServoWeb_ESP32.ino."""
    here = os.path.dirname(os.path.abspath(__file__))
    ino_path = os.path.join(here, "ServoWeb_ESP32.ino")
    html_path = os.path.join(here, "index.html")
    css_path = os.path.join(here, "style.css")

    if not os.path.exists(ino_path):
        die(f"not found: {ino_path}")

    with open(ino_path, encoding="utf-8") as f:
        ino = f.read()

    changes = []

    if os.path.exists(html_path):
        with open(html_path, encoding="utf-8") as f:
            html = f.read().rstrip()
        if 'HTMLRAW(' in html or ')HTMLRAW' in html:
            die("index.html contains the raw-string delimiter HTMLRAW. Rename it.")
        new_block = (
            'const char INDEX_HTML[] PROGMEM = R"HTMLRAW(\n'
            f'{html}\n'
            ')HTMLRAW";\n'
        )
        if not HTML_BLOCK_RE.search(ino):
            die("HTML markers (// === HTML_START === / HTML_END ===) not found in .ino")
        ino = HTML_BLOCK_RE.sub(lambda m: m.group(1) + new_block + m.group(3), ino)
        changes.append(f"HTML ({len(html)} bytes)")
    else:
        print(f"⚠ skipping HTML — {html_path} not found")

    if os.path.exists(css_path):
        with open(css_path, encoding="utf-8") as f:
            css = f.read().rstrip()
        if 'CSSRAW(' in css or ')CSSRAW' in css:
            die("style.css contains the raw-string delimiter CSSRAW. Rename it.")
        new_block = (
            'const char STYLE_CSS[] PROGMEM = R"CSSRAW(\n'
            f'{css}\n'
            ')CSSRAW";\n'
        )
        if not CSS_BLOCK_RE.search(ino):
            die("CSS markers (// === CSS_START === / CSS_END ===) not found in .ino")
        ino = CSS_BLOCK_RE.sub(lambda m: m.group(1) + new_block + m.group(3), ino)
        changes.append(f"CSS ({len(css)} bytes)")
    else:
        print(f"⚠ skipping CSS — {css_path} not found")

    if not changes:
        die("nothing to update.")

    with open(ino_path, "w", encoding="utf-8") as f:
        f.write(ino)
    print(f"✓ updated: {', '.join(changes)} → {os.path.basename(ino_path)}")
    print("  Re-upload the sketch to the ESP32 to apply.")


# ============================================================== argparse

def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="ServoWeb CLI — control PCA9685 servos via the ESP32 web API",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__.split("\n\n", 1)[1],
    )
    p.add_argument("--host", default=DEFAULT_HOST,
                   help=f"ESP32 IP/hostname (default: {DEFAULT_HOST})")

    sub = p.add_subparsers(dest="cmd", required=True, metavar="<command>")

    sub.add_parser("status", help="show all channel states + INA readings"
                   ).set_defaults(func=cmd_status)

    sp = sub.add_parser("move", help="move one channel: move <ch> <angle>")
    sp.add_argument("channel", type=int)
    sp.add_argument("angle",   type=int)
    sp.set_defaults(func=cmd_move)

    sp = sub.add_parser("release", help="release one (or all) channels")
    sp.add_argument("channel", type=int, nargs="?")
    sp.set_defaults(func=cmd_release)

    sub.add_parser("home", help="all connected channels → 90°"
                   ).set_defaults(func=cmd_home)

    sp = sub.add_parser("connect", help="mark a channel as connected")
    sp.add_argument("channel", type=int)
    sp.set_defaults(func=cmd_connect)

    sp = sub.add_parser("disconnect", help="unmark a channel")
    sp.add_argument("channel", type=int)
    sp.set_defaults(func=cmd_disconnect)

    sp = sub.add_parser("pose", help="apply a built-in pose: home | zero | max")
    sp.add_argument("name", choices=list(POSES.keys()))
    sp.set_defaults(func=cmd_pose)

    sp = sub.add_parser("watch", help="live status display")
    sp.add_argument("interval", type=float, nargs="?", default=1.0)
    sp.set_defaults(func=cmd_watch)

    sp = sub.add_parser("sweep", help="sweep a channel: sweep <ch> <start> <end> <step> [--dwell s]")
    sp.add_argument("channel", type=int)
    sp.add_argument("start",   type=int)
    sp.add_argument("end",     type=int)
    sp.add_argument("step",    type=int)
    sp.add_argument("--dwell", type=float, default=0.1, help="seconds between steps")
    sp.set_defaults(func=cmd_sweep)

    sub.add_parser("update-assets",
                   help="inject current index.html/style.css into the .ino"
                   ).set_defaults(func=cmd_update_assets)

    return p


def main() -> None:
    args = build_parser().parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
