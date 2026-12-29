#!/usr/bin/env python3
"""
Exact Reproducible Statistical Analysis & Audit Verification Engine for libfastpalette.

Pure Python standard library (zero external dependencies). Recalculates EVERY statistical
claim, p-value, Holm-Bonferroni adjusted p-value, effect size, confidence interval, TOST
equivalence bound, SyncDC seam total, progressive early-exit metric, and competitor
shootout summary directly from checked-in raw data under paper/data/.

Statistical methods implemented:
  1. Exact Dynamic-Programming Wilcoxon signed-rank test (zero Gaussian approximation when
     no ties are present; exact sign-flip / DP with average-rank handling for integer-scaled
     ranks when ties exist). Explicitly states H0, test direction (two-sided), and family size m.
  2. Holm-Bonferroni step-down FWER adjustment per explicitly defined family.
  3. Effect sizes:
     - Paired mean difference (delta_mean)
     - Hodges-Lehmann pseudomedian of paired differences (HL)
     - Rank-biserial correlation r_rb = (W+ - W-) / (W+ + W-) in [-1, +1]
     - 10,000-resample 95% percentile bootstrap CI of the paired mean difference (seed=42)
  4. Nonparametric / bootstrap TOST (Two One-Sided Tests) equivalence check at pre-specified
     equivalence margins (+/-0.05 dE00 and +/-0.10 dE00), using 90% bootstrap CI containment
     AND one-sided exact Wilcoxon tests against +margin and -margin, so we NEVER conflate
     "no significant difference detected" with statistical equivalence!

Outputs:
  - paper/data/stats_report.json
  - paper/data/stats_report.md
"""
import csv
import json
import math
import random
import statistics
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DATA_DIR = ROOT / "paper" / "data"


def wilcoxon_exact_dp(diffs, shift=0.0):
    """
    Exact DP Wilcoxon signed-rank test for H0: median(diffs) == shift.
    Returns dict with:
      n_total, n_nonzero, W_pos, W_neg, W_min, r_rb,
      p_two_sided, p_less (H1: diff < shift), p_greater (H1: diff > shift),
      method ('exact_dp' or 'exact_dp_half_ranks').
    """
    shifted = [d - shift for d in diffs]
    nz = [d for d in shifted if abs(d) > 1e-12]
    n = len(nz)
    if n == 0:
        return {
            "n_total": len(diffs), "n_nonzero": 0,
            "W_pos": 0.0, "W_neg": 0.0, "W_min": 0.0, "r_rb": 0.0,
            "p_two_sided": 1.0, "p_less": 0.5, "p_greater": 0.5,
            "method": "exact_dp",
        }

    ranked = sorted([(abs(d), 1 if d > 0 else -1) for d in nz], key=lambda x: x[0])
    # Assign average ranks (scaled by 2 so every rank is an exact integer!)
    ranks2 = []
    has_ties = False
    i = 0
    while i < n:
        j = i
        while j < n and abs(ranked[j][0] - ranked[i][0]) <= 1e-12:
            j += 1
        if j - i > 1:
            has_ties = True
        avg_r2 = (i + 1) + j  # 2 * avg_rank = (i+1 + j)
        for k in range(i, j):
            ranks2.append((avg_r2, ranked[k][1]))
        i = j

    tot2 = sum(r2 for r2, _ in ranks2)
    w_pos2 = sum(r2 for r2, s in ranks2 if s > 0)
    w_neg2 = tot2 - w_pos2

    # Exact subset-sum DP over integer ranks2 (exact for both untied and tied ranks!)
    if has_ties:
        dp = [0] * (tot2 + 1)
        dp[0] = 1
        cur_max = 0
        for r2, _ in ranks2:
            for s in range(cur_max, -1, -1):
                dp[s + r2] += dp[s]
            cur_max += r2
        total_comb = 1 << n
        p_le_wpos = sum(dp[: w_pos2 + 1]) / total_comb
        p_ge_wpos = sum(dp[w_pos2:]) / total_comb
        w_min2 = min(w_pos2, w_neg2)
        p_two = min(1.0, 2.0 * sum(dp[: w_min2 + 1]) / total_comb)
        method = "exact_dp_tied_ranks"
    else:
        max_w = n * (n + 1) // 2
        dp = [0] * (max_w + 1)
        dp[0] = 1
        cur_max = 0
        for r in range(1, n + 1):
            for s in range(cur_max, -1, -1):
                dp[s + r] += dp[s]
            cur_max += r
        total_comb = 1 << n
        w_pos = w_pos2 // 2
        w_neg = w_neg2 // 2
        w_min = min(w_pos, w_neg)
        p_le_wpos = sum(dp[: w_pos + 1]) / total_comb
        p_ge_wpos = sum(dp[w_pos:]) / total_comb
        p_two = min(1.0, 2.0 * sum(dp[: w_min + 1]) / total_comb)
        method = "exact_dp"

    w_pos_f = w_pos2 / 2.0
    w_neg_f = w_neg2 / 2.0
    r_rb = (w_pos_f - w_neg_f) / (w_pos_f + w_neg_f) if (w_pos_f + w_neg_f) > 0 else 0.0
    return {
        "n_total": len(diffs),
        "n_nonzero": n,
        "W_pos": w_pos_f,
        "W_neg": w_neg_f,
        "W_min": min(w_pos_f, w_neg_f),
        "r_rb": round(r_rb, 4),
        "p_two_sided": p_two,
        "p_less": p_le_wpos,     # H1: median(diff) < shift (i.e., method A < B when diff = A - B)
        "p_greater": p_ge_wpos,  # H1: median(diff) > shift
        "method": method,
    }


def hodges_lehmann(diffs):
    """Exact Hodges-Lehmann pseudomedian: median of all (d_i + d_j)/2 for i <= j."""
    n = len(diffs)
    if n == 0:
        return 0.0
    walsh = []
    for i in range(n):
        for j in range(i, n):
            walsh.append(0.5 * (diffs[i] + diffs[j]))
    walsh.sort()
    m = len(walsh)
    return walsh[m // 2] if m % 2 == 1 else 0.5 * (walsh[m // 2 - 1] + walsh[m // 2])


def bootstrap_mean_ci(vals, alpha=0.05, reps=10000, seed=42):
    rng = random.Random(seed)
    n = len(vals)
    means = [sum(vals[rng.randrange(n)] for _ in range(n)) / n for _ in range(reps)]
    means.sort()
    lo = means[int((alpha / 2.0) * reps)]
    hi = means[int((1.0 - alpha / 2.0) * reps)]
    return lo, hi


def holm_bonferroni(p_values):
    """Step-down Holm-Bonferroni FWER-adjusted p-values preserving original order."""
    m = len(p_values)
    indexed = sorted(enumerate(p_values), key=lambda x: x[1])
    adj = [0.0] * m
    running_max = 0.0
    for rank, (orig_i, p) in enumerate(indexed):
        val = min(1.0, p * (m - rank))
        if val > running_max:
            running_max = val
        adj[orig_i] = running_max
    return adj


def paired_summary(a_vals, b_vals, tost_margins=(0.05, 0.10)):
    """Full paired comparison for diffs = a_vals - b_vals (negative = A lower error / better)."""
    diffs = [a - b for a, b in zip(a_vals, b_vals)]
    n = len(diffs)
    mean_a = sum(a_vals) / n
    mean_b = sum(b_vals) / n
    mean_d = sum(diffs) / n
    hl = hodges_lehmann(diffs)
    ci95_lo, ci95_hi = bootstrap_mean_ci(diffs, alpha=0.05)
    ci90_lo, ci90_hi = bootstrap_mean_ci(diffs, alpha=0.10)
    w = wilcoxon_exact_dp(diffs, shift=0.0)
    wins_a = sum(1 for d in diffs if d < -1e-12)
    wins_b = sum(1 for d in diffs if d > 1e-12)
    ties = n - wins_a - wins_b

    tost = {}
    for eps in tost_margins:
        # TOST H0: |median(diff)| >= eps vs H1: -eps < median(diff) < +eps
        w_gt_neg = wilcoxon_exact_dp(diffs, shift=-eps)["p_greater"]
        w_lt_pos = wilcoxon_exact_dp(diffs, shift=+eps)["p_less"]
        p_tost = max(w_gt_neg, w_lt_pos)
        ci90_inside = (ci90_lo > -eps and ci90_hi < eps)
        tost[f"eps_{eps:.2f}"] = {
            "margin": eps,
            "p_tost_wilcoxon": p_tost,
            "equivalent_wilcoxon_05": bool(p_tost < 0.05),
            "equivalent_boot90_ci": bool(ci90_inside),
        }

    return {
        "n": n,
        "mean_a": mean_a,
        "mean_b": mean_b,
        "mean_diff": mean_d,
        "hodges_lehmann": hl,
        "ci95_mean_diff": [ci95_lo, ci95_hi],
        "ci90_mean_diff": [ci90_lo, ci90_hi],
        "wins_a": wins_a,
        "wins_b": wins_b,
        "ties": ties,
        "W_min": w["W_min"],
        "W_pos": w["W_pos"],
        "W_neg": w["W_neg"],
        "r_rb": w["r_rb"],
        "exact_p_two_sided": w["p_two_sided"],
        "wilcoxon_method": w["method"],
        "tost": tost,
    }


def analyze_colorspace():
    path = DATA_DIR / "colorspace_n33_per_image.csv"
    # data[(K, method)][scene] = {de00, ok, cam}
    data = defaultdict(dict)
    scenes = set()
    with open(path) as f:
        for r in csv.DictReader(f):
            K = int(r["K"])
            m = r["method"]
            s = r["scene"]
            scenes.add(s)
            data[(K, m)][s] = {
                "de00_rmse": float(r["de00_rmse"]),
                "ok_rmse": float(r["ok_rmse"]),
                "cam_rmse": float(r["cam_rmse"]),
            }
    scenes = sorted(scenes)
    ks = [8, 16, 64, 128]
    methods = [
        "l1_ok", "l1_lab", "l1_din99d", "l1_asinh",
        "cielab", "oklab", "din99d", "jzazbz203", "cam16_ucs",
        "oklab_wL", "oklab_asinh", "oklab_ce5",
    ]

    means_table = {}
    for K in ks:
        means_table[str(K)] = {}
        for m in methods:
            means_table[str(K)][m] = {
                met: round(sum(data[(K, m)][s][met] for s in scenes) / len(scenes), 5)
                for met in ("de00_rmse", "ok_rmse", "cam_rmse")
            }

    # Family 1 (24 tests per metric): 5-bit din99d vs 6 baselines x 4 K
    baselines6 = ["cielab", "oklab", "jzazbz203", "cam16_ucs", "oklab_asinh", "oklab_ce5"]
    families = {}
    for met in ("de00_rmse", "cam_rmse", "ok_rmse"):
        tests = []
        for K in ks:
            for b in baselines6:
                a_v = [data[(K, "din99d")][s][met] for s in scenes]
                b_v = [data[(K, b)][s][met] for s in scenes]
                st = paired_summary(a_v, b_v, tost_margins=(0.05, 0.10))
                tests.append({"K": K, "a": "din99d", "b": b, "metric": met, **st})
        adj = holm_bonferroni([t["exact_p_two_sided"] for t in tests])
        for t, hp in zip(tests, adj):
            t["holm_p"] = hp
        families[f"w5_din99d_vs_6baselines_{met}"] = {
            "family_size": len(tests),
            "test": "two-sided exact DP Wilcoxon signed-rank + Holm-Bonferroni",
            "H0": f"median({met}(din99d) - {met}(baseline)) == 0 across n={len(scenes)} unseen color DSLR photos",
            "tests": tests,
        }

    # Family 2 (16 tests): 4-bit L1 l1_din99d vs {l1_ok, l1_lab, l1_asinh, cielab} x 4 K on de00_rmse
    l1_tests = []
    for K in ks:
        for b in ["l1_ok", "l1_lab", "l1_asinh", "cielab"]:
            a_v = [data[(K, "l1_din99d")][s]["de00_rmse"] for s in scenes]
            b_v = [data[(K, b)][s]["de00_rmse"] for s in scenes]
            st = paired_summary(a_v, b_v, tost_margins=(0.05, 0.10))
            l1_tests.append({"K": K, "a": "l1_din99d", "b": b, "metric": "de00_rmse", **st})
    adj_l1 = holm_bonferroni([t["exact_p_two_sided"] for t in l1_tests])
    for t, hp in zip(l1_tests, adj_l1):
        t["holm_p"] = hp
    families["l1_din99d_vs_4baselines_de00_rmse"] = {
        "family_size": len(l1_tests),
        "test": "two-sided exact DP Wilcoxon signed-rank + Holm-Bonferroni",
        "H0": f"median(de00_rmse(l1_din99d) - de00_rmse(baseline)) == 0 across n={len(scenes)} unseen color DSLR photos",
        "tests": l1_tests,
    }

    return {"n_scenes": len(scenes), "means": means_table, "families": families}


def analyze_sparse_ac():
    path = DATA_DIR / "sparse_ac_24_per_image.csv"
    by_split = defaultdict(lambda: defaultdict(dict))  # split -> cap -> scene -> row
    with open(path) as f:
        for r in csv.DictReader(f):
            by_split[r["split"]][int(r["cap"])][r["scene"]] = {
                "de00_rmse": float(r["de00_rmse"]),
                "de00_p95": float(r["de00_p95"]),
                "med_ms": float(r["time_ms"]),
            }
    out = {}
    for sp in sorted(by_split.keys()):
        scenes = sorted(by_split[sp][0].keys())
        base_rmse = [by_split[sp][0][s]["de00_rmse"] for s in scenes]
        sp_out = {}
        tests = []
        for cap in (32, 64):
            cur_rmse = [by_split[sp][cap][s]["de00_rmse"] for s in scenes]
            st = paired_summary(cur_rmse, base_rmse, tost_margins=(0.02, 0.05, 0.10))
            st["cap"] = cap
            st["mean_ms_cap0"] = sum(by_split[sp][0][s]["med_ms"] for s in scenes) / len(scenes)
            st["mean_ms_cap"] = sum(by_split[sp][cap][s]["med_ms"] for s in scenes) / len(scenes)
            st["max_abs_delta"] = max(abs(a - b) for a, b in zip(cur_rmse, base_rmse))
            st["worst_delta"] = max(a - b for a, b in zip(cur_rmse, base_rmse))
            tests.append(st)
        adj = holm_bonferroni([t["exact_p_two_sided"] for t in tests])
        for t, hp in zip(tests, adj):
            t["holm_p"] = hp
            sp_out[f"cap{t['cap']}_vs_cap0"] = t
        out[sp] = {"n_scenes": len(scenes), "comparisons": sp_out}
    return out


def analyze_syncdc():
    path = DATA_DIR / "syncdc_seam_audit.csv"
    with open(path) as f:
        rows = list(csv.DictReader(f))
    by_file = defaultdict(list)
    for r in rows:
        by_file[r["file"]].append(r)

    total_files = len(by_file)
    elig_files = sum(1 for rs in by_file.values() if rs[0]["eligible"] == "1")
    # Older CSVs used a pass sentinel for fallbacks. There is no parallel
    # histogram to compare when the serial decoder handles the input.
    l1_exact = sum(1 for rs in by_file.values() if rs[0]["eligible"] == "1"
                   and all(r["l1_hist_exact"] == "1" for r in rs))
    pal_exact = sum(1 for rs in by_file.values() if all(r["palette_exact"] == "1" for r in rs))

    seam_rows = [r for r in rows if r["eligible"] == "1"]
    total_seams = len(seam_rows)
    blind_locks = sum(int(r["blind_lock"]) for r in seam_rows)
    fallbacks = [r for r in seam_rows if r["blind_lock"] == "0"]

    by_sub = defaultdict(lambda: {"files": set(), "seams": 0, "locks": 0, "exact_files": set()})
    for r in rows:
        sub = r["subsampling"]
        by_sub[sub]["files"].add(r["file"])
        if r["eligible"] == "1":
            by_sub[sub]["seams"] += 1
            by_sub[sub]["locks"] += int(r["blind_lock"])
        if r["palette_exact"] == "1" and (r["eligible"] != "1" or r["l1_hist_exact"] == "1"):
            by_sub[sub]["exact_files"].add(r["file"])

    sub_summary = {
        sub: {
            "files": len(v["files"]),
            "seams": v["seams"],
            "blind_locks": v["locks"],
            "lock_rate_pct": round(100.0 * v["locks"] / v["seams"], 2) if v["seams"] else None,
            "exact_files": len(v["exact_files"]),
        }
        for sub, v in sorted(by_sub.items())
    }
    return {
        "total_files": total_files,
        "eligible_files": elig_files,
        "fallback_files": total_files - elig_files,
        "l1_exact_files": l1_exact,
        "palette_exact_files": pal_exact,
        "total_seams": total_seams,
        "blind_locks": blind_locks,
        "lock_rate_pct": round(100.0 * blind_locks / total_seams, 2) if total_seams else 0.0,
        "continuation_fallbacks": [
            {"file": r["file"], "subsampling": r["subsampling"], "cut_idx": int(r["cut_idx"]), "n_head_ck": int(r["n_head_ck"])}
            for r in fallbacks
        ],
        "by_subsampling": sub_summary,
    }


def analyze_progressive():
    path = DATA_DIR / "progressive_audit.csv"
    with open(path) as f:
        rows = list(csv.DictReader(f))
    by_v = defaultdict(list)
    for r in rows:
        by_v[r["variant"]].append(r)

    summary = {}
    for v, rs in sorted(by_v.items()):
        n = len(rs)
        fp_vals = [float(r["fp_de00_rmse"]) for r in rs]
        al0_vals = [float(r["ref_al0_dc_de00_rmse"]) for r in rs]
        full_vals = [float(r["ref_full_idct_de00_rmse"]) for r in rs]
        summary[v] = {
            "n": n,
            "fast_path_pct": round(100.0 * sum(int(r["fast_path_taken"]) for r in rs) / n, 1),
            "dc_grid_fallback_pct": round(100.0 * sum(int(r["used_dc_grid"]) for r in rs) / n, 1),
            "mean_bytes_skipped_pct": round(sum(float(r["bytes_skipped_pct"]) for r in rs) / n, 2),
            "min_bytes_skipped_pct": round(min(float(r["bytes_skipped_pct"]) for r in rs), 2),
            "max_bytes_skipped_pct": round(max(float(r["bytes_skipped_pct"]) for r in rs), 2),
            "mean_fp_ms": round(sum(float(r["fp_ms"]) for r in rs) / n, 3),
            "mean_turbo_1_8_ms": round(sum(float(r["turbo_1_8_ms"]) for r in rs) / n, 3),
            "mean_turbo_1_1_ms": round(sum(float(r["turbo_1_1_ms"]) for r in rs) / n, 3),
            "vs_al0_dc": paired_summary(fp_vals, al0_vals, tost_margins=(0.05, 0.10)),
            "vs_full_idct": paired_summary(fp_vals, full_vals, tost_margins=(0.10, 0.20)),
        }
    return {"total_files": len(rows), "variants": summary}


def analyze_competitors():
    path = DATA_DIR / "competitor_benchmarks_raw.json"
    if not path.exists():
        return None
    raw = json.loads(path.read_text())
    summary_4k = {}
    for eco, cases in raw["ecosystems"].items():
        for case in cases:
            for name, method in case["methods"].items():
                samples = method["samples_ms"]
                if (len(samples) != method["n_runs"] or not samples or
                        any(not math.isfinite(x) or x <= 0 for x in samples) or
                        abs(statistics.median(samples) - method["median_ms"]) > 0.0001):
                    raise ValueError(f"Invalid samples or median: {eco}/{case['input_key']}/{name}")
        c4k = [c for c in cases if c["size"] == 3840]
        summary_4k[eco] = {}
        for c in c4k:
            fmt = c["fmt"]
            ms = c["methods"]
            fp_best_k = "fp_t4" if ms["fp_t4"]["median_ms"] <= ms["fp_t1"]["median_ms"] else "fp_t1"
            fp_best = ms[fp_best_k]
            rivals = {k: v for k, v in ms.items() if not k.startswith("fp_")}
            summary_4k[eco][fmt] = {
                "fp_best": {
                    "method": fp_best_k,
                    "median_ms": fp_best["median_ms"],
                    "iqr_ms": fp_best["iqr_ms"],
                    "ci95_ms": fp_best["ci95_median_ms"],
                    "de00_rmse": fp_best["de00_rmse"],
                },
                "rivals": {
                    k: {
                        "class": v["class"],
                        "median_ms": v["median_ms"],
                        "iqr_ms": v["iqr_ms"],
                        "ci95_ms": v["ci95_median_ms"],
                        "de00_rmse": v["de00_rmse"],
                        "palette_k": v["palette_k"],
                        "speedup_vs_fp_best": round(v["median_ms"] / fp_best["median_ms"], 2),
                    }
                    for k, v in rivals.items()
                },
            }
    return {"host": raw["host"], "summary_4k": summary_4k}


def write_markdown(report, out_md: Path):
    lines = [
        "# Recalculated Statistical & Audit Report (`libfastpalette`)",
        "",
        "Generated automatically from checked-in raw data under `paper/data/` by `benchmarks/repro/analyze_stats.py`.",
        "",
        "## 1. Perceptual-Space Evaluation (`n = 33` Unseen Real Color DSLR Photos)",
        "",
        "All hypothesis tests use exact dynamic-programming two-sided Wilcoxon signed-rank tests with Holm-Bonferroni FWER adjustment per explicitly stated family, accompanied by Hodges-Lehmann pseudomedian (`HL`), rank-biserial correlation (`r_rb`), and 10,000-resample 95% bootstrap CIs.",
        "",
    ]

    cs = report["colorspace"]
    for fam_key, fam in cs["families"].items():
        lines.append(f"### Family: `{fam_key}` (`m = {fam['family_size']}` tests)")
        lines.append(f"- **H0:** `{fam['H0']}`")
        lines.append(f"- **Test:** {fam['test']}")
        lines.append("")
        lines.append("| K | Comparison | Mean Diff | HL | 95% Boot CI | `r_rb` | Wins | Exact `p` | Holm `p` | TOST `±0.05` `p` | TOST `±0.10` `p` |")
        lines.append("|---:|---|---:|---:|---|---:|---:|---:|---:|---:|---:|")
        for t in fam["tests"]:
            ci = t["ci95_mean_diff"]
            p05 = t["tost"]["eps_0.05"]["p_tost_wilcoxon"]
            p10 = t["tost"]["eps_0.10"]["p_tost_wilcoxon"]
            lines.append(
                f"| {t['K']} | `{t['a']}` vs `{t['b']}` | {t['mean_diff']:+.5f} | {t['hodges_lehmann']:+.5f} "
                f"| `[{ci[0]:+.4f}, {ci[1]:+.4f}]` | {t['r_rb']:+.3f} | {t['wins_a']}/{t['n']} "
                f"| {t['exact_p_two_sided']:.3e} | {t['holm_p']:.3e} | {p05:.3e} | {p10:.3e} |"
            )
        lines.append("")

    lines.append("## 2. `SparseAC-DC` Full-Frame Natural-Photo Regression Audit (`589,824 px`, `st = 1`)")
    lines.append("")
    lines.append("| Split | Comparison | `n` | Mean Diff (`ΔE₀₀`) | HL | 95% Boot CI | `r_rb` | Exact `p` | Holm `p` | TOST `±0.05` `p` | TOST `±0.10` `p` |")
    lines.append("|---|---|---:|---:|---:|---|---:|---:|---:|---:|---:|")
    for sp, d in report["sparse_ac"].items():
        for ck, t in d["comparisons"].items():
            ci = t["ci95_mean_diff"]
            lines.append(
                f"| `{sp}` | `{ck}` | {t['n']} | {t['mean_diff']:+.4f} | {t['hodges_lehmann']:+.4f} "
                f"| `[{ci[0]:+.4f}, {ci[1]:+.4f}]` | {t['r_rb']:+.3f} | {t['exact_p_two_sided']:.4f} | {t['holm_p']:.4f} "
                f"| {t['tost']['eps_0.05']['p_tost_wilcoxon']:.4e} | {t['tost']['eps_0.10']['p_tost_wilcoxon']:.4e} |"
            )
    lines.append("")

    sd = report["syncdc"]
    lines.append("## 3. `SyncDC-JPEG` Blind Seam & Bit-Exact Audit")
    lines.append("")
    lines.append(
        f"- **Files audited:** `{sd['total_files']}` (`{sd['eligible_files']}` eligible SyncDC, `{sd['fallback_files']}` fallback)\n"
        f"- **Bit-exact passes:** Eligible L1 histograms `{sd['l1_exact_files']}/{sd['eligible_files']}`, Palette `{sd['palette_exact_files']}/{sd['total_files']}`\n"
        f"- **Interior seams:** `{sd['blind_locks']}/{sd['total_seams']}` (`{sd['lock_rate_pct']:.2f}%`) blind locks; "
        f"`{len(sd['continuation_fallbacks'])}` exact continuation fallbacks"
    )
    lines.append("")

    pg = report["progressive"]
    lines.append(f"## 4. Multi-Encoder Progressive JPEG Audit (`n = {pg['total_files']}` files)")
    lines.append("")
    lines.append("| Variant | `n` | Fast-Path | `dc_grid` Fallback | Mean Skipped | `fp_ms` | `turbo 1/8 ms` | `Δ vs Al=0 DC` (95% CI) | `Δ vs Full 1/1 IDCT` (95% CI) |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|---|---|")
    for v, d in pg["variants"].items():
        c1 = d["vs_al0_dc"]["ci95_mean_diff"]
        c2 = d["vs_full_idct"]["ci95_mean_diff"]
        lines.append(
            f"| `{v}` | {d['n']} | {d['fast_path_pct']:.1f}% | {d['dc_grid_fallback_pct']:.1f}% | {d['mean_bytes_skipped_pct']:.2f}% "
            f"| {d['mean_fp_ms']:.3f} | {d['mean_turbo_1_8_ms']:.3f} "
            f"| {d['vs_al0_dc']['mean_diff']:+.4f} `[{c1[0]:+.4f}, {c1[1]:+.4f}]` "
            f"| {d['vs_full_idct']['mean_diff']:+.4f} `[{c2[0]:+.4f}, {c2[1]:+.4f}]` |"
        )
    lines.append("")
    # Show a fixed thread policy alongside the original best-of-two JSON.
    if report["competitors"]:
        raw = json.loads((DATA_DIR / "competitor_benchmarks_raw.json").read_text())
        lines += ["## 5. Archived 4K results with parallel JPEG requested", "",
                  "The same setting applies to every format. Only eligible baseline JPEGs run in parallel. "
                  "The JSON also retains the historical faster-of-two summary.", "",
                  "| Ecosystem | Format | Serial ms | Parallel requested ms | Fastest rival | Rival ms | Rival / requested |",
                  "|---|---|---:|---:|---|---:|---:|"]
        for eco, cases in raw["ecosystems"].items():
            for case in cases:
                if case["size"] != 3840:
                    continue
                ms = case["methods"]
                serial = ms["fp_t1"]["median_ms"]
                auto = ms["fp_t4"]["median_ms"]
                rival, name = min((v["median_ms"], k) for k, v in ms.items() if not k.startswith("fp_"))
                lines.append(f"| {eco} | {case['fmt']} | {serial:.3f} | {auto:.3f} | `{name}` | {rival:.3f} | {rival / auto:.2f}× |")
        lines.append("")
    out_md.write_text("\n".join(lines))


def main():
    report = {
        "colorspace": analyze_colorspace(),
        "sparse_ac": analyze_sparse_ac(),
        "syncdc": analyze_syncdc(),
        "progressive": analyze_progressive(),
        "competitors": analyze_competitors(),
    }
    out_json = DATA_DIR / "stats_report.json"
    out_md = DATA_DIR / "stats_report.md"
    out_json.write_text(json.dumps(report, indent=2))
    write_markdown(report, out_md)
    print(f"Wrote {out_json} and {out_md}")


if __name__ == "__main__":
    main()
