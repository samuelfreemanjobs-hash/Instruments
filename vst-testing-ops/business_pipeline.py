"""Monorepo QA pipeline — mirrors CI and optional product smoke tests."""

from __future__ import annotations

import json
import os
import subprocess
import sys
import time
from dataclasses import asdict, dataclass, field, replace
from enum import Enum
from pathlib import Path
from typing import Callable

OPS_ROOT = Path(__file__).resolve().parent
REPO_ROOT = OPS_ROOT.parent
REPORTS_DIR = OPS_ROOT / "reports"
ERROR_LOG = OPS_ROOT / "error_log.txt"
BUILD_LOG = OPS_ROOT / "last_build.log"
REPORT_JSON = OPS_ROOT / "last_run_report.json"
ORCHESTRATOR = REPO_ROOT / "scripts" / "vst" / "run_pluginval.py"

# Wave9090 uses a nested build dir (see Wave9090/ARCHITECTURE.md)
WAVE9090_VST3_BUNDLE = (
    REPO_ROOT / "build/Wave9090/Wave9090_artefacts/Release/VST3/WAVE-9090.vst3"
)
WAVE9090_VST3_DISCOVER = REPO_ROOT / "build/Wave9090/Wave9090_artefacts/Release/VST3"
PLUGG_VA_VST3_BUNDLE = (
    REPO_ROOT / "build/PluggVA/PluggVA_artefacts/Release/VST3/Plugg VA.vst3"
)
JUNOVA_VST3_BUNDLE = REPO_ROOT / "build/Junova-X/JunovaX_artefacts/Release/VST3/Junova-X.vst3"
JUNOVA_CLAP_BUNDLE = REPO_ROOT / "build/Junova-X/JunovaX_artefacts/Release/CLAP/Junova-X.clap"


class StageId(str, Enum):
    CONFIGURE = "configure"
    BUILD = "build"
    ARTEFACTS = "artefacts"
    DETERMINISM = "determinism"
    GOLDEN = "golden"
    WAVE9090_TESTS = "wave9090_tests"
    PLUGINVAL = "pluginval"
    DISKLORDZ_WEB = "disklordz_web"
    FACTORY_VST_BUILD = "factory_vst_build"
    FACTORY_VST_ARTEFACT = "factory_vst_artefact"
    FACTORY_PLUGINVAL = "factory_pluginval"
    FACTORY_AUDIO = "factory_audio"
    JUNOVA_FINISH = "junova_finish"


@dataclass
class StageResult:
    stage: StageId
    ok: bool
    duration_s: float
    output: str = ""

    def to_dict(self) -> dict:
        d = asdict(self)
        d["stage"] = self.stage.value
        return d


@dataclass
class PipelineConfig:
    configure: bool = True
    build_all: bool = True
    check_artefacts: bool = True
    determinism: bool = True
    golden: bool = True
    wave9090_tests: bool = True
    pluginval: bool = True
    disklordz_web: bool = False
    junova_finish: bool = False
    junova_finish_mode: str = "ci"
    build_jobs: int | None = None
    factory_plugin: str | None = None


@dataclass
class PipelineRun:
    profile: str
    started_at: float
    finished_at: float = 0.0
    stages: list[StageResult] = field(default_factory=list)

    @property
    def ok(self) -> bool:
        return all(s.ok for s in self.stages)

    def to_dict(self) -> dict:
        return {
            "profile": self.profile,
            "ok": self.ok,
            "started_at": self.started_at,
            "finished_at": self.finished_at,
            "duration_s": self.finished_at - self.started_at,
            "stages": [s.to_dict() for s in self.stages],
        }


def _run(
    cmd: list[str],
    *,
    cwd: Path | None = None,
    env: dict | None = None,
    timeout_s: float | None = None,
) -> tuple[int, str]:
    try:
        proc = subprocess.run(
            cmd,
            cwd=str(cwd or REPO_ROOT),
            capture_output=True,
            text=True,
            env=env,
            check=False,
            timeout=timeout_s,
        )
    except subprocess.TimeoutExpired as exc:
        out = (exc.stdout or "") + (exc.stderr or "")
        return 124, out + f"\n[timeout after {timeout_s}s]\n"
    out = (proc.stdout or "") + (proc.stderr or "")
    return proc.returncode, out


def ensure_cmake_configured(project_root: Path | None = None) -> tuple[bool, str]:
    root = project_root or REPO_ROOT
    build = root / "build"
    if (build / "CMakeCache.txt").is_file():
        return True, "CMake cache present.\n"
    build.mkdir(parents=True, exist_ok=True)
    cmd = [
        "cmake",
        "-B",
        "build",
        "-DCMAKE_BUILD_TYPE=Release",
    ]
    if sys.platform != "win32":
        cmd.extend(["-DCMAKE_CXX_COMPILER=g++-12", "-DCMAKE_C_COMPILER=gcc-12"])
    code, out = _run(cmd, cwd=root)
    return code == 0, out


def stage_configure() -> StageResult:
    t0 = time.time()
    ok, out = ensure_cmake_configured(REPO_ROOT)
    return StageResult(StageId.CONFIGURE, ok, time.time() - t0, out)


def stage_build(jobs: int | None) -> StageResult:
    t0 = time.time()
    cmd = ["cmake", "--build", "build"]
    if jobs:
        cmd.extend(["-j", str(jobs)])
    else:
        cmd.append("-j")
    if sys.platform == "win32":
        cmd.extend(["--config", "Release"])
    code, out = _run(cmd)
    BUILD_LOG.write_text(out, encoding="utf-8")
    return StageResult(StageId.BUILD, code == 0, time.time() - t0, out)


def stage_artefacts() -> StageResult:
    t0 = time.time()
    checks = [
        REPO_ROOT / "build/JDUpgraded_artefacts/Release/VST3/JD Upgraded.vst3",
        REPO_ROOT / "build/JDUpgraded_artefacts/Release/CLAP/JD Upgraded.clap",
        REPO_ROOT / "build/JDUpgraded_artefacts/Release/Standalone/JD Upgraded",
        WAVE9090_VST3_BUNDLE,
        JUNOVA_VST3_BUNDLE,
        JUNOVA_CLAP_BUNDLE,
        REPO_ROOT / "build/Junova-X/JunovaX_artefacts/Release/Standalone/Junova-X",
        REPO_ROOT / "build/Junova-X/JunovaOfflineRender",
    ]
    lines: list[str] = []
    ok = True
    for path in checks:
        exists = path.is_dir() or (path.is_file() and os.access(path, os.X_OK))
        mark = "OK" if exists else "MISSING"
        if not exists:
            ok = False
        lines.append(f"[{mark}] {path.relative_to(REPO_ROOT)}")
    return StageResult(StageId.ARTEFACTS, ok, time.time() - t0, "\n".join(lines) + "\n")


def stage_determinism() -> StageResult:
    t0 = time.time()
    render = REPO_ROOT / "build/OfflineRender"
    diff = REPO_ROOT / "build/SpectralDiff"
    if not render.is_file() or not diff.is_file():
        return StageResult(
            StageId.DETERMINISM,
            False,
            time.time() - t0,
            "OfflineRender or SpectralDiff missing — run full build first.\n",
        )
    a, b = "/tmp/jdupg-ops-a.wav", "/tmp/jdupg-ops-b.wav"
    code1, o1 = _run([str(render), a, "0", "60", "100", "0.5", "44100"])
    code2, o2 = _run([str(render), b, "0", "60", "100", "0.5", "44100"])
    code3, o3 = _run([str(diff), a, b, "--max-rms-db", "-80", "--max-spectral-db", "0.25"])
    out = o1 + o2 + o3
    ok = code1 == code2 == code3 == 0
    return StageResult(StageId.DETERMINISM, ok, time.time() - t0, out)


def stage_golden() -> StageResult:
    t0 = time.time()
    script = REPO_ROOT / "tests/golden/verify_golden.sh"
    if not script.is_file():
        return StageResult(StageId.GOLDEN, False, time.time() - t0, "verify_golden.sh not found\n")
    code, out = _run(["bash", str(script)])
    return StageResult(StageId.GOLDEN, code == 0, time.time() - t0, out)


def stage_wave9090_tests() -> StageResult:
    t0 = time.time()
    chunks: list[str] = []
    ok = True

    tests_bin = REPO_ROOT / "build/Wave9090/Wave9090Tests"
    if tests_bin.is_file() and os.access(tests_bin, os.X_OK):
        code, out = _run([str(tests_bin)])
        chunks.append(out)
        ok = ok and code == 0
    else:
        code, out = _run(["ctest", "--test-dir", "build", "-R", "Wave9090", "--output-on-failure"])
        chunks.append(out)
        if code != 0 and "No tests were found" in out:
            return StageResult(
                StageId.WAVE9090_TESTS,
                False,
                time.time() - t0,
                "Wave9090 tests not registered — run a full build (cmake --build build -j).\n" + out,
            )
        ok = ok and code == 0

    code, out = _run(["ctest", "--test-dir", "build", "-R", "Junova", "--output-on-failure"])
    chunks.append(f"=== Junova ctest ===\n{out}")
    if code != 0 and "No tests were found" not in out:
        ok = False

    junova_bin = REPO_ROOT / "build/Junova-X/JunovaXTests"
    if junova_bin.is_file() and os.access(junova_bin, os.X_OK):
        code, out = _run([str(junova_bin)])
        chunks.append(f"=== JunovaXTests ===\n{out}")
        ok = ok and code == 0

    return StageResult(StageId.WAVE9090_TESTS, ok, time.time() - t0, "".join(chunks))


def _factory_vst3_bundle(plugin_name: str) -> Path | None:
    base = REPO_ROOT / "vst" / plugin_name / "build"
    if not base.is_dir():
        return None
    for path in sorted(base.rglob("*.vst3")):
        if path.is_dir():
            return path
    return None


def stage_factory_vst_build(plugin_name: str) -> StageResult:
    t0 = time.time()
    script = REPO_ROOT / "tools/build-vst.sh"
    if not script.is_file():
        return StageResult(
            StageId.FACTORY_VST_BUILD,
            False,
            time.time() - t0,
            "tools/build-vst.sh not found\n",
        )
    juce = REPO_ROOT / "vst/JUCE/CMakeLists.txt"
    if not juce.is_file():
        return StageResult(
            StageId.FACTORY_VST_BUILD,
            False,
            time.time() - t0,
            "JUCE missing — git submodule update --init vst/JUCE\n",
        )
    code, out = _run(["bash", str(script), plugin_name], timeout_s=3600)
    BUILD_LOG.write_text(out, encoding="utf-8")
    return StageResult(StageId.FACTORY_VST_BUILD, code == 0, time.time() - t0, out)


def stage_factory_vst_artefact(plugin_name: str) -> StageResult:
    t0 = time.time()
    bundle = _factory_vst3_bundle(plugin_name)
    if bundle is None:
        return StageResult(
            StageId.FACTORY_VST_ARTEFACT,
            False,
            time.time() - t0,
            f"No .vst3 under vst/{plugin_name}/build\n",
        )
    return StageResult(
        StageId.FACTORY_VST_ARTEFACT,
        True,
        time.time() - t0,
        f"[OK] {bundle.relative_to(REPO_ROOT)}\n",
    )


def stage_factory_pluginval(plugin_name: str) -> StageResult:
    t0 = time.time()
    bundle = _factory_vst3_bundle(plugin_name)
    if bundle is None or not ORCHESTRATOR.is_file():
        return StageResult(
            StageId.FACTORY_PLUGINVAL,
            False,
            time.time() - t0,
            "Missing bundle or run_pluginval.py\n",
        )
    env = os.environ.copy()
    bin_pv = OPS_ROOT / "bin" / "pluginval"
    if bin_pv.is_file():
        env["PLUGINVAL_BIN"] = str(bin_pv)
    code, out = _run(
        [sys.executable, str(ORCHESTRATOR), "--plugin", str(bundle)],
        env=env,
        timeout_s=300,
    )
    return StageResult(StageId.FACTORY_PLUGINVAL, code == 0, time.time() - t0, out)


def stage_factory_audio(plugin_name: str) -> StageResult:
    t0 = time.time()
    script = REPO_ROOT / "disklordz/vst-factory/tools/analyze_wav.py"
    if not script.is_file():
        return StageResult(
            StageId.FACTORY_AUDIO,
            True,
            time.time() - t0,
            "skip: analyze_wav.py missing\n",
        )
    dogfood = REPO_ROOT / "disklordz/vst-factory/data/meter-tap-dogfood.json"
    wav: Path | None = None
    if dogfood.is_file():
        try:
            meta = json.loads(dogfood.read_text(encoding="utf-8"))
            if meta.get("plugin_name") == plugin_name:
                candidate = REPO_ROOT / meta.get("fixture_wav", "")
                if candidate.is_file():
                    wav = candidate
        except json.JSONDecodeError:
            pass
    if wav is None:
        return StageResult(
            StageId.FACTORY_AUDIO,
            True,
            time.time() - t0,
            f"skip: no factory-audio fixture for {plugin_name}\n",
        )
    code, out = _run([sys.executable, str(script), str(wav)], timeout_s=120)
    return StageResult(StageId.FACTORY_AUDIO, code == 0, time.time() - t0, out)


def stage_pluginval() -> StageResult:
    t0 = time.time()
    if not ORCHESTRATOR.is_file():
        return StageResult(StageId.PLUGINVAL, False, time.time() - t0, "Missing run_pluginval.py\n")
    env = os.environ.copy()
    bin_pv = OPS_ROOT / "bin" / "pluginval"
    if bin_pv.is_file():
        env["PLUGINVAL_BIN"] = str(bin_pv)
    bundles = [
        REPO_ROOT / "build/JDUpgraded_artefacts/Release/VST3/JD Upgraded.vst3",
        WAVE9090_VST3_BUNDLE,
        PLUGG_VA_VST3_BUNDLE,
        JUNOVA_VST3_BUNDLE,
    ]
    chunks: list[str] = []
    for bundle in bundles:
        if not bundle.is_dir():
            chunks.append(f"[skip missing] {bundle}\n")
            continue
        code, out = _run(
            [sys.executable, str(ORCHESTRATOR), "--plugin", str(bundle)],
            env=env,
            timeout_s=300,
        )
        chunks.append(out)
        if code != 0:
            return StageResult(StageId.PLUGINVAL, False, time.time() - t0, "".join(chunks))
    return StageResult(StageId.PLUGINVAL, True, time.time() - t0, "".join(chunks))


def stage_junova_finish() -> StageResult:
    t0 = time.time()
    script = REPO_ROOT / "Junova-X/scripts/finish_line.sh"
    if not script.is_file():
        return StageResult(
            StageId.JUNOVA_FINISH,
            False,
            time.time() - t0,
            "finish_line.sh not found\n",
        )
    mode = os.environ.get("JUNOVA_FINISH_MODE", "ci")
    env = os.environ.copy()
    env["JUNOVA_FINISH_MODE"] = mode
    env.setdefault("JUNOVA_FINISH_SKIP_PACKAGE", "0")
    code, out = _run(["bash", str(script), "--mode", mode], env=env)
    return StageResult(StageId.JUNOVA_FINISH, code == 0, time.time() - t0, out)


def stage_disklordz_web() -> StageResult:
    t0 = time.time()
    website = REPO_ROOT / "disklordz/website"
    inbox = REPO_ROOT / "disklordz/daw-inbox"
    if not (website / "package.json").is_file():
        return StageResult(StageId.DISKLORDZ_WEB, False, time.time() - t0, "disklordz/website missing\n")
    chunks: list[str] = []
    ok = True
    for label, cwd, cmd in [
        ("website npm ci", website, ["npm", "ci"]),
        ("website npm run build", website, ["npm", "run", "build"]),
        ("daw-inbox npm ci", inbox, ["npm", "ci"]),
        ("daw-inbox syntax", inbox, ["node", "--check", "bin/watch.mjs"]),
    ]:
        if label.startswith("daw-inbox") and not (inbox / "package.json").is_file():
            chunks.append(f"[skip] {label}\n")
            continue
        code, out = _run(cmd, cwd=cwd)
        chunks.append(f"=== {label} (exit {code}) ===\n{out[-4000:]}\n")
        if code != 0:
            ok = False
            break
    return StageResult(StageId.DISKLORDZ_WEB, ok, time.time() - t0, "".join(chunks))


STAGE_RUNNERS: dict[StageId, Callable[[], StageResult]] = {
    StageId.CONFIGURE: stage_configure,
    StageId.ARTEFACTS: stage_artefacts,
    StageId.DETERMINISM: stage_determinism,
    StageId.GOLDEN: stage_golden,
    StageId.WAVE9090_TESTS: stage_wave9090_tests,
    StageId.PLUGINVAL: stage_pluginval,
    StageId.DISKLORDZ_WEB: stage_disklordz_web,
    StageId.JUNOVA_FINISH: stage_junova_finish,
}


def _build_stage(jobs: int | None) -> Callable[[], StageResult]:
    return lambda: stage_build(jobs)


PROFILES: dict[str, PipelineConfig] = {
    "ci": PipelineConfig(disklordz_web=False),
    "ci-verify": PipelineConfig(
        configure=False,
        build_all=False,
        check_artefacts=True,
        determinism=True,
        golden=True,
        wave9090_tests=True,
        pluginval=True,
        disklordz_web=False,
        junova_finish=True,
        junova_finish_mode="ci",
    ),
    "junova-ship": PipelineConfig(
        configure=True,
        build_all=True,
        check_artefacts=True,
        determinism=True,
        golden=True,
        wave9090_tests=True,
        pluginval=True,
        disklordz_web=False,
        junova_finish=True,
        junova_finish_mode="full",
    ),
    "full": PipelineConfig(
        disklordz_web=True,
        junova_finish=True,
        junova_finish_mode="full",
    ),
    "plugin-quick": PipelineConfig(
        configure=False,
        build_all=False,
        check_artefacts=False,
        determinism=False,
        golden=False,
        wave9090_tests=False,
        pluginval=True,
    ),
    "dsp-only": PipelineConfig(
        configure=False,
        build_all=False,
        check_artefacts=False,
        determinism=True,
        golden=True,
        wave9090_tests=False,
        pluginval=False,
        disklordz_web=False,
    ),
    "factory": PipelineConfig(
        configure=False,
        build_all=False,
        check_artefacts=False,
        determinism=False,
        golden=False,
        wave9090_tests=False,
        pluginval=False,
        disklordz_web=False,
        factory_plugin=None,
    ),
    "factory-audio": PipelineConfig(
        configure=False,
        build_all=False,
        check_artefacts=False,
        determinism=False,
        golden=False,
        wave9090_tests=False,
        pluginval=False,
        disklordz_web=False,
        factory_plugin=None,
    ),
}


def resolve_stages(
    config: PipelineConfig,
    profile: str = "ci",
) -> list[tuple[StageId, Callable[[], StageResult]]]:
    if config.factory_plugin:
        name = config.factory_plugin
        if profile == "factory-audio":
            return [(StageId.FACTORY_AUDIO, lambda n=name: stage_factory_audio(n))]
        return [
            (StageId.FACTORY_VST_BUILD, lambda n=name: stage_factory_vst_build(n)),
            (StageId.FACTORY_VST_ARTEFACT, lambda n=name: stage_factory_vst_artefact(n)),
            (StageId.FACTORY_PLUGINVAL, lambda n=name: stage_factory_pluginval(n)),
        ]
    stages: list[tuple[StageId, Callable[[], StageResult]]] = []
    if config.configure:
        stages.append((StageId.CONFIGURE, STAGE_RUNNERS[StageId.CONFIGURE]))
    if config.build_all:
        stages.append((StageId.BUILD, _build_stage(config.build_jobs)))
    if config.check_artefacts:
        stages.append((StageId.ARTEFACTS, STAGE_RUNNERS[StageId.ARTEFACTS]))
    if config.determinism:
        stages.append((StageId.DETERMINISM, STAGE_RUNNERS[StageId.DETERMINISM]))
    if config.golden:
        stages.append((StageId.GOLDEN, STAGE_RUNNERS[StageId.GOLDEN]))
    if config.wave9090_tests:
        stages.append((StageId.WAVE9090_TESTS, STAGE_RUNNERS[StageId.WAVE9090_TESTS]))
    if config.pluginval:
        stages.append((StageId.PLUGINVAL, STAGE_RUNNERS[StageId.PLUGINVAL]))
    if config.disklordz_web:
        stages.append((StageId.DISKLORDZ_WEB, STAGE_RUNNERS[StageId.DISKLORDZ_WEB]))
    if config.junova_finish:

        def _junova_finish_runner() -> StageResult:
            prev = os.environ.get("JUNOVA_FINISH_MODE")
            os.environ["JUNOVA_FINISH_MODE"] = config.junova_finish_mode
            try:
                return stage_junova_finish()
            finally:
                if prev is None:
                    os.environ.pop("JUNOVA_FINISH_MODE", None)
                else:
                    os.environ["JUNOVA_FINISH_MODE"] = prev

        stages.append((StageId.JUNOVA_FINISH, _junova_finish_runner))
    return stages


def run_pipeline(
    profile: str = "ci",
    config: PipelineConfig | None = None,
    *,
    stop_on_fail: bool = True,
    progress_cb: Callable[[StageResult], None] | None = None,
) -> PipelineRun:
    if config is None:
        cfg = replace(PROFILES.get(profile, PROFILES["ci"]))
    else:
        cfg = config
    run = PipelineRun(profile=profile, started_at=time.time())
    REPORTS_DIR.mkdir(parents=True, exist_ok=True)

    for stage_id, runner in resolve_stages(cfg, profile=profile):
        result = runner()
        run.stages.append(result)
        if progress_cb:
            progress_cb(result)
        if not result.ok:
            tail = result.output[-20000:]
            ERROR_LOG.write_text(
                f"Stage failed: {stage_id.value}\n\n{tail}",
                encoding="utf-8",
            )
            if stop_on_fail:
                break

    run.finished_at = time.time()
    if run.ok:
        ERROR_LOG.unlink(missing_ok=True)

    REPORT_JSON.write_text(json.dumps(run.to_dict(), indent=2), encoding="utf-8")
    stamp = time.strftime("%Y%m%d-%H%M%S")
    (REPORTS_DIR / f"run-{stamp}.json").write_text(json.dumps(run.to_dict(), indent=2), encoding="utf-8")
    return run


def fleet_status() -> dict[str, bool]:
    """Quick health of key build outputs."""
    paths = {
        "JD Upgraded VST3": REPO_ROOT / "build/JDUpgraded_artefacts/Release/VST3/JD Upgraded.vst3",
        "JD Upgraded CLAP": REPO_ROOT / "build/JDUpgraded_artefacts/Release/CLAP/JD Upgraded.clap",
        "OfflineRender": REPO_ROOT / "build/OfflineRender",
        "Wave9090 VST3": WAVE9090_VST3_BUNDLE,
        "Junova-X VST3": JUNOVA_VST3_BUNDLE,
        "pluginval cached": OPS_ROOT / "bin/pluginval",
    }
    return {name: p.is_dir() or p.is_file() for name, p in paths.items()}
