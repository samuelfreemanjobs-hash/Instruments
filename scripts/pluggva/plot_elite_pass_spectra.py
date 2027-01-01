#!/usr/bin/env python3
"""Generate before/after spectrum PNGs for Plugg VA elite pass evidence."""

from __future__ import annotations

import json
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import wave

REPO = Path(__file__).resolve().parents[2]
ELITE_DIR = REPO / "PluggVA" / "Docs" / "elite-pass"


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
        sampwidth = wf.getsampwidth()
    if sampwidth == 2:
        samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    else:
        raise ValueError(f"unsupported width in {path}")
    return samples, sr


def harmonic_alias_ratio_db(samples: np.ndarray, sr: int, f0: float) -> float:
    n = min(len(samples), 65536)
    seg = samples[-n:]
    win = np.hanning(n)
    mag = np.abs(np.fft.rfft(seg * win))
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    harm = 1e-12
    alias = 1e-12
    for i, h in enumerate(mag):
        hz = freqs[i]
        if hz < 40 or hz > sr * 0.48:
            continue
        near = any(abs(hz - k * f0) / max(k * f0, 1.0) < 0.03 for k in range(1, 19))
        if near:
            harm = max(harm, h)
        else:
            alias = max(alias, h)
    return float(20.0 * np.log10(harm / alias))


def spectrum_db(samples: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = min(len(samples), 65536)
    seg = samples[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(seg * win)
    mag = np.abs(spec) + 1e-12
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def plot_drive_matrix_heatmap(matrix_path: Path, out_path: Path) -> None:
    data = json.loads(matrix_path.read_text())
    notes = data["midi_notes"]
    drives = data["drive_norms"]
    cells = data["hf_alias_vs_signal_db"]

    grid = np.full((len(drives), len(notes)), np.nan)
    for j, note in enumerate(notes):
        for i, drive in enumerate(drives):
            key = f"{note}_{drive}"
            if key in cells:
                grid[i, j] = cells[key]["delta_db"]

    fig, ax = plt.subplots(figsize=(11, 4.5), dpi=120)
    im = ax.imshow(
        grid,
        aspect="auto",
        origin="lower",
        cmap="RdYlGn",
        vmin=-1.0,
        vmax=8.0,
        extent=[notes[0] - 0.5, notes[-1] + 0.5, -0.5, len(drives) - 0.5],
    )
    ax.set_xlabel("MIDI note")
    ax.set_ylabel("Drive amount index")
    ax.set_yticks(range(len(drives)))
    ax.set_yticklabels([f"{d:.2f}" for d in drives])
    ax.set_title("HF alias vs signal improvement (elite − PR #173), dB")
    cbar = fig.colorbar(im, ax=ax, label="Delta HF alias ratio (dB)")
    cbar.ax.axhline(2.0, color="white", linewidth=0.8, linestyle="--")
    fig.tight_layout()
    fig.savefig(out_path)
    plt.close(fig)
    print(f"wrote {out_path}")


def main() -> None:
    ELITE_DIR.mkdir(parents=True, exist_ok=True)
    pairs = [
        (
            "spectrum_drive_before_after.png",
            ELITE_DIR / "demo_before_drive_legacy_E5_mono.wav",
            ELITE_DIR / "demo_after_drive_oversampled_E5_mono.wav",
            "Before (PR #173 hold 2× drive)",
            "After (half-band 2×/4× + ADAA drive)",
            "Plugg VA — E5 saw + drive 0.88",
            "inharmonic_suppression_db_pass173",
            "inharmonic_suppression_db_elite",
            "inharmonic suppression",
            (200, 18000),
        ),
        (
            "spectrum_filterzip_before_after.png",
            ELITE_DIR / "demo_before_filterzip_pluck_C4_mono.wav",
            ELITE_DIR / "demo_after_filterzip_pluck_C4_mono.wav",
            "Before (instant filter CV)",
            "After (14 ms filter CV slew)",
            "Plugg VA — C4 pluck, filt env 100%",
            "filter_env_zipper_hf_band_power_unsmoothed",
            "filter_env_zipper_hf_band_power_smoothed",
            "HF/LF margin",
            (80, 8000),
        ),
        (
            "spectrum_cutoff_step_zipper_before_after.png",
            ELITE_DIR / "demo_before_cutoff_step_zipper_mono.wav",
            ELITE_DIR / "demo_after_cutoff_step_zipper_mono.wav",
            "Before (hygiene off)",
            "After (macro slew + anti-click)",
            "Plugg VA — blockwise cutoff+drive steps (64 spb)",
            "cutoff_step_block_edge_jump_unsmoothed",
            "cutoff_step_block_edge_jump_smoothed",
            "Block-edge jump",
            (80, 12000),
        ),
        (
            "spectrum_unison_square_before_after.png",
            ELITE_DIR / "demo_before_unison_square_pass5_mono.wav",
            ELITE_DIR / "demo_after_unison_square_pass6_bl_mono.wav",
            "Before (pass #5 / 2× polyBLEP square)",
            "After (pass #6 Fourier odd-harmonic square)",
            "Plugg VA — D#6 square supersaw (5-voice, spread 38¢)",
            "square_hf_alias_ratio_db_pass5",
            "square_hf_alias_ratio_db_elite",
            "HF alias ratio (higher elite better)",
            (400, 20000),
        ),
        (
            "spectrum_unison_lead_before_after.png",
            ELITE_DIR / "demo_before_unison_lead_pass4_mono.wav",
            ELITE_DIR / "demo_after_unison_lead_pass5_os_mono.wav",
            "Before (pass #4 / PR #224 single-rate polyBLEP)",
            "After (pass #5 band-limited saw + unison bias)",
            "Plugg VA — D#6 supersaw lead (5-voice, spread 38¢)",
            "unison_hf_alias_ratio_db_pass4",
            "unison_hf_alias_ratio_db_elite",
            "HF alias ratio (higher elite better)",
            (400, 20000),
        ),
        (
            "spectrum_filter_selfosc_before_after.png",
            ELITE_DIR / "demo_before_filter_selfosc_pass3_mono.wav",
            ELITE_DIR / "demo_after_filter_selfosc_tpt_mono.wav",
            "Before (pass #3 ZDF feedback)",
            "After (TPT SVF resonance tracking)",
            "Plugg VA — high-res self-osc (cutoff 0.82, res 0.95)",
            "filter_self_osc_freq_error_pct_pass3",
            "filter_self_osc_freq_error_pct_elite",
            "Self-osc freq error (%)",
            (200, 18000),
        ),
    ]

    metrics: dict = {}
    metrics_path = ELITE_DIR / "measurements.json"
    if metrics_path.exists():
        metrics = json.loads(metrics_path.read_text())

    f0 = 659.26
    before_wav = ELITE_DIR / "demo_before_drive_legacy_E5_mono.wav"
    after_wav = ELITE_DIR / "demo_after_drive_oversampled_E5_mono.wav"
    if before_wav.exists() and after_wav.exists():
        b, srb = read_mono_wav(before_wav)
        a, _ = read_mono_wav(after_wav)
        metrics["harmonic_alias_ratio_db_pass173"] = harmonic_alias_ratio_db(b, srb, f0)
        metrics["harmonic_alias_ratio_db_elite"] = harmonic_alias_ratio_db(a, srb, f0)
        metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    matrix_path = ELITE_DIR / "drive_matrix.json"
    if matrix_path.exists():
        plot_drive_matrix_heatmap(
            matrix_path, ELITE_DIR / "drive_matrix_delta_heatmap.png"
        )

    for (
        fname,
        before,
        after,
        before_label,
        after_label,
        title,
        key_b,
        key_a,
        metric_label,
        xlim,
    ) in pairs:
        if not before.exists() or not after.exists():
            continue
        fb, srb = read_mono_wav(before)
        fa, sra = read_mono_wav(after)
        assert srb == sra
        xb, yb = spectrum_db(fb, srb)
        xa, ya = spectrum_db(fa, sra)

        level_note = ""
        if "filter_selfosc" in fname:
            n_tail = min(len(fb), len(fa), 65536)
            tail_b = fb[-n_tail:]
            tail_a = fa[-n_tail:]
            rms_b = float(np.sqrt(np.mean(tail_b**2)) + 1e-18)
            rms_a = float(np.sqrt(np.mean(tail_a**2)) + 1e-18)
            level_note = f"tail RMS ratio {rms_a / rms_b:.2f}x ({20.0 * np.log10(rms_a / rms_b):+.1f} dB)"
            yb = yb - np.max(yb)
            ya = ya - np.max(ya)
            ymax = 6.0
        else:
            ymax = max(np.max(yb), np.max(ya))

        fig, axes = plt.subplots(2, 1, figsize=(10, 7), dpi=120, sharex=True)

        axes[0].plot(xb, yb, label=before_label, color="#e45756", alpha=0.9)
        axes[0].plot(xa, ya, label=after_label, color="#4c78a8", alpha=0.9)
        axes[0].set_xlim(*xlim)
        axes[0].set_ylim(ymax - 80, ymax + 6)
        axes[0].set_ylabel("Magnitude (dB)")
        subtitle = title + " (offline measurement)"
        if "filter_selfosc" in fname:
            subtitle += " — peaks normalized to 0 dB for overlay"
        axes[0].set_title(subtitle)
        axes[0].grid(True, alpha=0.25)
        axes[0].legend(loc="upper right")

        # Difference panel — shape delta (peaks aligned for self-osc).
        ydiff = ya - yb
        axes[1].plot(xa, ydiff, color="#2a9d8f", linewidth=1.0)
        axes[1].axhline(0.0, color="#666666", linewidth=0.8)
        axes[1].set_xlim(*xlim)
        ymin = float(np.percentile(ydiff, 2))
        ymaxd = float(np.percentile(ydiff, 98))
        pad = max(3.0, (ymaxd - ymin) * 0.15)
        axes[1].set_ylim(ymin - pad, ymaxd + pad)
        axes[1].set_xlabel("Frequency (Hz)")
        axes[1].set_ylabel("After − before (dB)")
        axes[1].grid(True, alpha=0.25)

        if key_b in metrics and key_a in metrics:
            if "filter_selfosc" in fname and "filter_resonance_tracking_delta_pct" in metrics:
                delta = metrics["filter_resonance_tracking_delta_pct"]
                txt = (
                    f"{metric_label}: {metrics[key_b]:.2f}% -> {metrics[key_a]:.2f}% "
                    f"(pass4 +{delta:.2f} pct-pts). {level_note}"
                )
            elif "cutoff_step" in fname and "cutoff_step_zipper_delta_db" in metrics:
                txt = f"{metric_label}: delta {metrics['cutoff_step_zipper_delta_db']:.1f} dB HF (smoothed lower)"
            elif "filterzip" in fname and "filter_env_zipper_hf_band_delta_db" in metrics:
                txt = f"{metric_label}: delta {metrics['filter_env_zipper_hf_band_delta_db']:.1f} dB HF (smoothed lower)"
            elif "unison_square" in fname and "pass6_primary_improvement_delta_db" in metrics:
                txt = (
                    f"{metric_label}: {metrics[key_b]:.1f} -> {metrics[key_a]:.1f} dB; "
                    f"osc-only alias floor +{metrics['pass6_primary_improvement_delta_db']:.1f} dB"
                )
            elif "unison_lead" in fname and "pass5_primary_improvement_delta_db" in metrics:
                txt = (
                    f"{metric_label}: {metrics[key_b]:.1f} -> {metrics[key_a]:.1f} dB; "
                    f"osc-only alias floor +{metrics['pass5_primary_improvement_delta_db']:.1f} dB"
                )
            else:
                txt = f"{metric_label}: {metrics[key_b]:.1f} -> {metrics[key_a]:.1f}"
            axes[0].text(0.02, 0.02, txt, transform=axes[0].transAxes, fontsize=9, va="bottom")
        out = ELITE_DIR / fname
        fig.tight_layout()
        fig.savefig(out)
        plt.close(fig)
        print(f"wrote {out}")


if __name__ == "__main__":
    main()