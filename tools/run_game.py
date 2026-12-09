# SPDX-License-Identifier: GPL-3.0-or-later
"""Launch an ISO build by receipt, or a separately installed runner."""
import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import subprocess
import sys

from extract_iso import package_root, sha256


def build_inputs(root, receipt_path=None):
    private = (root / "private").resolve()
    selected = private / "active-build.json"
    if receipt_path is None and selected.is_file():
        receipt_path = root / json.loads(selected.read_text(encoding="utf-8"))["receipt"]
    if receipt_path is None:
        receipts = [path for path in private.glob("setup-*/build-receipt.json")
                    if json.loads(path.read_text(encoding="utf-8")).get("status") == "built-unverified"]
        if len(receipts) > 1:
            raise ValueError("Multiple builds found. Drop the intended build-receipt.json onto RunGame.cmd.")
        if not receipts:
            return None
        receipt_path = receipts[0]
    receipt_path = Path(receipt_path).resolve(strict=True)
    if not receipt_path.is_relative_to(private):
        raise ValueError("Build receipt must be inside this checkout's private folder.")
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    if receipt.get("status") != "built-unverified":
        raise ValueError("Build is incomplete; see its build-receipt.json and logs.")
    # The Windows launcher's Renderer choice; elsewhere the only runner already draws with SDL GPU.
    key = "vulkan_runner" if vulkan_requested() else "runner"
    if key not in receipt:
        raise ValueError("This build has no Vulkan renderer. Build the game again, or choose Direct3D 11.")
    # Current receipts name paths relative to the game folder, so it can move; older ones are absolute.
    runner = (root / receipt[key]).resolve(strict=True)
    disc = (root / receipt["disc"]).resolve(strict=True)
    if not runner.is_relative_to(private) or not disc.is_relative_to(private):
        raise ValueError("Build paths must remain inside this checkout's private folder.")
    images = list(disc.glob("*.xbe"))
    if len(images) != 1:
        raise ValueError("Expected exactly one root XBE in the built disc.")
    if sha256(runner) != receipt[key + "_sha256"] or sha256(images[0]) != receipt["xbe_sha256"]:
        raise ValueError("Runner or game executable differs from the build receipt; rebuild before launching.")
    return runner, images[0], receipt_path


def vulkan_requested():
    return sys.platform == "win32" and os.environ.get("RECOMP_RENDERER") == "vulkan"


def launch(root, receipt_path=None):
    built = build_inputs(root, receipt_path)
    if built is not None:
        runner, image, receipt_path = built
        print(f"Using build receipt: {receipt_path}", flush=True)
        return run(runner, image, root, receipt_path)
    if vulkan_requested():
        raise ValueError("The Vulkan renderer needs a build from BuildGame.cmd. Build the game, or choose Direct3D 11.")
    candidates = [root / "recomp_program_runner.exe",
                  root / "recomp_program_runner",
                  root / "build/recomp-program/Release/recomp_program_runner.exe",
                  root / "build/recomp-program/recomp_program_runner"]
    runner = next((path for path in candidates if path.is_file()), None)
    if runner is None:
        raise ValueError("No playable runner found. Drop your ISO onto BuildGame.cmd first; "
                         "see docs/building.md for required build tools.")
    imported = root / "private/imported-disc"
    receipt = json.loads((imported / "receipt.json").read_text(encoding="utf-8"))
    if receipt.get("status") != "extracted":
        raise ValueError("Extraction is incomplete. Drop your ISO onto ExtractIso.cmd first.")
    images = list((imported / "disc").glob("*.xbe"))
    if len(images) != 1:
        raise ValueError("Expected exactly one root XBE in the extracted disc; cannot choose safely.")
    release_path = root / "release.json"
    if release_path.is_file():
        release = json.loads(release_path.read_text(encoding="utf-8"))
        if sha256(runner) != release["runner_sha256"] or sha256(images[0]) != release["xbe_sha256"]:
            raise ValueError("Runner or game executable does not match this release.")
    return run(runner, images[0], root, release_path if release_path.is_file() else None)


# What the game does when its title screen is left idle; see docs/title-idle.md.
TITLE_IDLE = ("default", "no-cutscene", "cpu-exhibition")
# Frames a demo scene cut holds when the launcher's "Shorter demo cuts" is on.
DEMO_CUT_HOLD_SHORT = "12"


def saved_launcher_settings(root):
    path = root / "private" / "launcher.json"
    try:
        settings = json.loads(path.read_text(encoding="utf-8"))
        idle = settings.get("title_idle")
        return {"RECOMP_D3D_SCALE": f"{int(settings.get('height', 480)) / 480:.4f}",
                "RECOMP_D3D_MSAA": str(int(settings.get("msaa", 1))),
                "RECOMP_D3D_SMAA": "1" if settings.get("smaa") else "0",
                # On by default, as in the Windows launcher; the SDL GPU presenter draws it too.
                "RECOMP_D3D_FOG": "0" if settings.get("fog") is False else "1",
                "RECOMP_AUDIO_GAIN": f"{int(settings.get('volume', 100)) / 100:.4f}",
                "RECOMP_MUSIC_SHUFFLE": "1" if settings.get("shuffle") else "0",
                "RECOMP_UNLOCK_SWIMSUITS": "1" if settings.get("unlock_swimsuits") else "0",
                "RECOMP_TITLE_IDLE": idle if idle in TITLE_IDLE else "default",
                **({"RECOMP_DEMO_CUT_HOLD": DEMO_CUT_HOLD_SHORT}
                   if settings.get("demo_cut_hold") is True else {}),
                **({"RECOMP_FREE_CAMERA": "1"}
                   if settings.get("free_camera") is True else {})}
    except (OSError, ValueError, TypeError, AttributeError, OverflowError):
        return {}


def arcade_launcher_settings(root):
    """Arcade mode (RECOMP_ARCADE=1, RunArcade.cmd) skips the launcher, so it
    takes the launcher's saved display, quality and volume choices from
    private/launcher.json. Gameplay choices (title idle, demo cuts, free
    camera, unlocked swimsuits) stay out: the arcade sets its own. A cabinet
    starts in borderless fullscreen unless the launcher saved "windowed"."""
    try:
        saved = json.loads((root / "private" / "launcher.json").read_text(encoding="utf-8-sig"))
        if not isinstance(saved, dict):
            saved = {}
    except (OSError, ValueError):
        saved = {}

    def number(key, default):
        try:
            return float(saved.get(key, default))
        except (TypeError, ValueError):
            return float(default)

    def flag(key, default=False):
        value = saved.get(key, default)
        return "1" if value is True else "0"

    def text(value):
        return f"{value:.4f}".rstrip("0").rstrip(".")

    settings = {
        "RECOMP_D3D_WINDOW_MODE": "windowed" if saved.get("windowMode") == "windowed" else "borderless",
        "RECOMP_D3D_WINDOW_HEIGHT": str(int(number("windowHeight", 0))),
        "RECOMP_D3D_SCALE": text(number("height", 1080) / 480),
        "RECOMP_D3D_MSAA": str(int(number("msaa", 1))),
        "RECOMP_D3D_SMAA": flag("smaa"),
        "RECOMP_D3D_UPSCALE": saved.get("upscale") if saved.get("upscale") in ("fsr", "bilinear") else "fsr",
        "RECOMP_D3D_SHARPNESS": text(number("sharpness", 50) / 100),
        "RECOMP_D3D_ANISOTROPY": str(int(number("anisotropy", 0))),
        "RECOMP_D3D_SUN_SHADOW": flag("sun_shadows"),
        "RECOMP_D3D_VRR": flag("vrr"),
        "RECOMP_D3D_FOG": "0" if saved.get("fog") is False else "1",
        "RECOMP_D3D_PIXEL_LIGHTING": flag("pixelLighting"),
        "RECOMP_D3D_SMOOTH_NORMALS": flag("smoothNormals"),
        "RECOMP_D3D_RTGI": flag("rtgi"),
        "RECOMP_D3D_RTGI_STRENGTH": text(number("rtgiStrength", 1)),
        "RECOMP_D3D_RTGI_HITCOLOR": flag("rtgiHitColor", True),
        "RECOMP_AUDIO_GAIN": text(number("volume", 100) / 100),
        "RECOMP_MUSIC_SHUFFLE": flag("shuffle"),
    }
    if saved.get("dlss") in ("dlaa", "quality", "balanced", "performance", "ultra"):
        settings["RECOMP_D3D_DLSS"] = saved["dlss"]
    if saved.get("frameRate") in ("120", "auto", "unlocked"):
        settings["RECOMP_SPLIT_RATE"] = saved["frameRate"]
    if saved.get("renderer") in ("d3d11", "vulkan"):
        settings["RECOMP_RENDERER"] = saved["renderer"]
    return settings


def apply_arcade_settings(root):
    if os.environ.get("RECOMP_ARCADE") != "1":
        return
    for name, value in arcade_launcher_settings(root).items():
        os.environ.setdefault(name, value)


def run(runner, image, root, receipt_path=None):
    log_path = root / "private" / ("run-" + datetime.now().strftime("%Y%m%d-%H%M%S-%f") + ".log")
    env = dict(os.environ, RECOMP_USER_MUSIC=str(root / "private" / "UserMusic"))
    if os.name != "nt":
        # Launcher.cmd passes its choices in the environment; run_game.sh
        # applies the choices launcher.sh saved.
        for name, value in saved_launcher_settings(root).items():
            env.setdefault(name, value)
    env.setdefault("RECOMP_AUDIO_GAIN", "1")  # the launcher's Volume choice overrides this
    env.setdefault("RECOMP_PERF_COUNTER", "1")
    # The runner starts in the disc folder, where "private/arcade.dat" has no
    # folder to go in: keep arcade progress in this checkout's private folder.
    env.setdefault("RECOMP_ARCADE_FILE", str(root / "private" / "arcade.dat"))
    # Same for the picker portraits (private/arcade-portraits/<Girl>.tga): the
    # runner's relative guesses miss when the disc folder sits deeper.
    env.setdefault("RECOMP_ARCADE_PORTRAITS", str(root / "private" / "arcade-portraits"))
    print(f"Starting runner. Log: {log_path}", flush=True)
    with log_path.open("x", encoding="utf-8") as log:
        log.write(f"Build receipt: {receipt_path or 'legacy runner; no build receipt selected'}\n"
                  f"Runner SHA-256: {sha256(runner)}\nGame executable SHA-256: {sha256(image)}\n")
        if receipt_path:
            receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
            for key in ("recipe_sha256", "lifter_revision", "lifter_patch_sha256",
                        "program_manifest_sha256", "generation_parity"):
                if key in receipt:
                    log.write(f"{key}: {receipt[key]}\n")
        log.flush()
        result = subprocess.run([str(runner), "--xbe", str(image), "--vsync"],
                                cwd=image.parent, env=env, stdout=log,
                                stderr=subprocess.STDOUT)
    print(f"Runner exited with code {result.returncode}. See {log_path}")
    return result.returncode


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", nargs="?", type=Path, help="Select a private build-receipt.json")
    args = parser.parse_args()
    try:
        apply_arcade_settings(package_root())
        sys.exit(launch(package_root(), args.receipt))
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"Cannot launch: {error}", file=sys.stderr)
        sys.exit(1)
