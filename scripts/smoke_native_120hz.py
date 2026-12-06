#!/usr/bin/env python3
"""Drive a real local race and record independent simulation/presentation rates."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import time

ROOT = Path(__file__).resolve().parent.parent

# Track picker directions from the default City selection.
COURSES = {
    "city": (1, ()),
    "sierra": (2, ("down",)),
    "peninsula": (3, ("right",)),
    "napa": (4, ("right", "down")),
    "pacific": (5, ("right", "right")),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=["x86", "x64"], default="x86")
    parser.add_argument("--config", choices=["Debug", "Release"], default="Release")
    parser.add_argument("--data-dir", required=True)
    parser.add_argument("--preset", type=int, choices=[30, 60, 120], default=120)
    parser.add_argument("--fps", type=int, choices=[30, 60, 90, 120], default=None,
                        help="runtime-only presentation override")
    parser.add_argument("--course", choices=COURSES, default="city")
    parser.add_argument("--left-route", action="store_true")
    parser.add_argument("--no-cops", action="store_true")
    parser.add_argument("--require-finish", action="store_true")
    parser.add_argument("--opponents", type=int, default=14)
    parser.add_argument("--pad", action="store_true")
    parser.add_argument("--classic", action="store_true")
    parser.add_argument("--idle", action="store_true")
    parser.add_argument("--pause", action="store_true")
    parser.add_argument("--low-res", action="store_true")
    parser.add_argument("--inset", action="store_true")
    parser.add_argument("--widescreen", action="store_true")
    parser.add_argument("--duration", type=int, default=40)
    parser.add_argument("--race-speed", type=int, default=1)
    args = parser.parse_args()
    if not 0 <= args.opponents <= 250 or not 1 <= args.race_speed <= 20 or args.duration < 20:
        parser.error("opponents: 0 to 250; race-speed: 1 to 20; duration: at least 20 seconds")
    if args.classic and not args.pad:
        parser.error("--classic requires --pad")
    if args.classic and args.left_route:
        parser.error("--left-route uses the standard keyboard or pad driver")
    build = ROOT / "build"
    if args.arch == "x64":
        build /= "x64"
    executable = build / args.config.lower() / "bin/rr95.exe"
    if not executable.is_file():
        parser.error(f"Game executable not found: {executable}")
    profile = "classic" if args.classic else "pad" if args.pad else "keys"
    route = "left" if args.left_route else "right"
    native = args.preset == 120
    physics = 120 if native else 60
    render_cap = min(args.fps or args.preset, physics)
    label = f"{time.time_ns()}-{render_cap}-{profile}-{args.course}-{route}"
    folder = ROOT / "build/native120" / label
    folder.mkdir(parents=True)
    settings = folder / "rr95.ini"
    flag = lambda value: "true" if value else "false"
    settings.write_text(
        f"[Features]\nnative_120hz = {flag(native)}\nskip_intro_and_credits = true\n"
        f"ps1_controls = {flag(args.classic)}\nrace_music = false\nhq_music = false\n"
        f"\n[Display]\nwindow_width = 1280\nwindow_height = {720 if args.widescreen else 960}\nframe_limit = {args.preset}\ninteger_scaling = false\n"
        f"high_res_races = {flag(not args.low_res)}\nhigh_res_bikers = true\nhigh_res_cars = true\n"
        f"widescreen = {flag(args.widescreen)}\ninset_view = {flag(args.inset)}\n"
        f"\n[Race]\nopponents = {args.opponents}\nstart_position = 0\ndashboard = full\n"
        "\n[Sound]\nmenu_music_muted = true\n"
    )
    log = folder / "run.log"
    command = [str(executable), "--data-dir", args.data_dir, "--settings", str(settings),
               "--log", str(log), "--quit-after-ms", str(args.duration * 1000), "--log-dialogs",
               "--capture-frames", str(folder / "frames"), "--capture-max", str(max(10, args.duration // 5 + 1)),
               "--capture-interval", "5000",
               "--race-speed", str(args.race_speed)]
    if args.fps is not None:
        command += ["--render-fps", str(args.fps)]
    if args.pad:
        command += ["--virtual-pad"]
        for at in (4000, 7000, 10000):
            command += ["--pad", f"{at}:a:150"]
        if args.classic:
            if not args.idle:
                command += ["--pad", f"14500:a:{args.duration * 1000 - 15000}"]
            command += ["--pad", "19000:lx@-12000:700", "--pad", "21500:lx@12000:700"]
        else:
            command += ["--pad-autopilot"]
            if args.idle:
                command += ["--autopilot-idle"]
    else:
        command += ["--autopilot-idle" if args.idle else "--autopilot"]
        for at in (4000, 7000, 10000):
            command += ["--press", f"{at}:return"]
    if args.left_route:
        command += ["--autopilot-left"]
    if args.no_cops:
        command += ["--no-cops"]
    course_id, directions = COURSES[args.course]
    # Use keyboard directions for track selection even when driving with the pad.
    for i, direction in enumerate(directions):
        command += ["--press", f"{5500 + 500 * i}:{direction}"]
    if args.pause:
        command += ["--press", "24000:pause", "--press", "27000:pause"]
    print(f"Running {args.config} {label}, {args.opponents} opponents, {args.duration} seconds", flush=True)
    started = time.monotonic()
    result = subprocess.run(command, timeout=args.duration + 60)
    text = log.read_text(errors="replace") if log.exists() else ""
    samples = [tuple(map(float, match)) for match in re.findall(
        r"(?:native120|frame_limit): ([\d.]+) steps/s, ([\d.]+) frames/s, (\d+) overdue steps", text)]
    outcomes = [int(value) for value in re.findall(r"autopilot: race outcome (\d+)", text)]
    positions = [int(value) for value in re.findall(r"autopilot: frame \d+, z (\d+),", text)]
    courses = [int(value) for value in re.findall(r"achievements: race on course (\d+)", text)]
    report = {"arch": args.arch, "config": args.config, "native": native, "render_cap": render_cap, "preset": args.preset,
              "physics_target": physics,
              "course": args.course, "courses_started": courses, "route": route, "race_outcomes": outcomes,
              "furthest_tile": max(positions, default=0),
              "profile": profile, "opponents": args.opponents, "race_speed": args.race_speed,
              "duration": time.monotonic() - started, "return_code": result.returncode,
              "samples": samples, "captures": len(list((folder / "frames").glob("*.png"))),
              "log": str(log), "settings": str(settings)}
    if samples:
        report["mean_physics_hz"] = sum(sample[0] for sample in samples) / len(samples)
        report["mean_render_fps"] = sum(sample[1] for sample in samples) / len(samples)
        report["max_backlog"] = max(sample[2] for sample in samples)
    (folder / "result.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2), flush=True)
    if result.returncode:
        raise SystemExit(f"Game exited with status {result.returncode} (see {log})")
    if courses != [course_id]:
        raise SystemExit(f"Expected one start on course {course_id}, got {courses} (see {log})")
    if not samples:
        raise SystemExit(f"No race timing samples (see {log})")
    if args.require_finish and not any(outcome in (2, 3) for outcome in outcomes):
        raise SystemExit("The run did not finish a race")


if __name__ == "__main__":
    main()
