"""Weighted affine calibration with held-out validation and coefficient covariance.

Input reference uncertainty is required; result is a numerical fit, not a
calibration certificate. Source and independent reference identities retained.
"""

import math

from .common import encode, number, sha


def fit(document):
    allowed = {
        "instrument_id",
        "reference_id",
        "classification",
        "training",
        "validation",
        "acceptance_max_error_v",
        "coverage_factor",
    }
    if (
        type(document) is not dict
        or set(document) - allowed
        or {
            "instrument_id",
            "reference_id",
            "classification",
            "training",
            "validation",
        }
        - set(document)
    ):
        raise ValueError("calibration fields")
    if (
        not document["instrument_id"]
        or not document["reference_id"]
        or document["instrument_id"] == document["reference_id"]
    ):
        raise ValueError("independent source/reference identities required")
    if document["classification"] not in (
        "simulated",
        "instrument-recorded-unverified",
        "firmware-measured",
    ):
        raise ValueError("calibration provenance")
    training = document["training"]
    validation = document["validation"]
    if (
        type(training) is not list
        or not 3 <= len(training) <= 10000
        or type(validation) is not list
        or not 2 <= len(validation) <= 10000
    ):
        raise ValueError("at least 3 training and 2 held-out points required")
    ids = set()
    for split in (training, validation):
        for p in split:
            if (
                type(p) is not dict
                or set(p)
                != {"id", "observed_v", "reference_v", "reference_u_v", "observed_u_v"}
                or p["id"] in ids
            ):
                raise ValueError("calibration row fields or reused sample identity")
            ids.add(p["id"])
            for k in ("observed_v", "reference_v"):
                number(p[k], 0, 3.3, k)
            number(p["reference_u_v"], 1e-12, 3.3, "reference_u_v")
            number(p["observed_u_v"], 0, 3.3, "observed_u_v")
    # Iterated weights include the declared X uncertainty; diagonal only (no supplied correlations).
    # Use fsum for stable, accurately rounded reductions across supported Python versions.
    gain = 1.0
    offset = 0.0
    for _ in range(20):
        weights = [
            1 / (p["reference_u_v"] ** 2 + (gain * p["observed_u_v"]) ** 2)
            for p in training
        ]
        sw = math.fsum(weights)
        mx = math.fsum(w * p["observed_v"] for w, p in zip(weights, training)) / sw
        my = math.fsum(w * p["reference_v"] for w, p in zip(weights, training)) / sw
        sxx = math.fsum(
            w * (p["observed_v"] - mx) ** 2 for w, p in zip(weights, training)
        )
        sxy = math.fsum(
            w * (p["observed_v"] - mx) * (p["reference_v"] - my)
            for w, p in zip(weights, training)
        )
        if sxx <= 1e-20:
            raise ValueError("calibration gain is unidentifiable")
        next_gain = sxy / sxx
        next_offset = my - next_gain * mx
        if abs(next_gain - gain) < 1e-12:
            gain, offset = next_gain, next_offset
            break
        gain, offset = next_gain, next_offset
    residuals = [p["reference_v"] - (gain * p["observed_v"] + offset) for p in training]
    dof = len(training) - 2
    chi2 = math.fsum(w * r * r for w, r in zip(weights, residuals))
    scale = max(1.0, chi2 / dof)
    var_gain = scale / sxx
    var_offset = scale * (1 / sw + mx * mx / sxx)
    cov = -scale * mx / sxx
    k = number(document.get("coverage_factor", 2.0), 1, 10, "coverage_factor")
    limit = document.get("acceptance_max_error_v")
    if limit is not None:
        number(limit, 0, 3.3, "acceptance_max_error_v")
    checks = []
    for p in validation:
        predicted = gain * p["observed_v"] + offset
        u = math.sqrt(
            max(
                0,
                var_offset
                + p["observed_v"] ** 2 * var_gain
                + 2 * p["observed_v"] * cov,
            )
            + (gain * p["observed_u_v"]) ** 2
            + p["reference_u_v"] ** 2
        )
        checks.append(
            {
                "id": p["id"],
                "reference_v": p["reference_v"],
                "predicted_v": predicted,
                "error_v": predicted - p["reference_v"],
                "combined_standard_u_v": u,
                "expanded_u_v": k * u,
            }
        )
    return {
        "schema": "demotest.calibration/1",
        "classification": "calculated",
        "source_classification": document["classification"],
        "source_sha256": sha(encode(document)),
        "instrument_id": document["instrument_id"],
        "reference_id": document["reference_id"],
        "gain": gain,
        "offset_v": offset,
        "covariance": {
            "offset_variance": var_offset,
            "gain_variance": var_gain,
            "offset_gain_covariance": cov,
        },
        "degrees_of_freedom": dof,
        "weighted_reduced_chi_square": chi2 / dof,
        "training_residual_rms_v": math.sqrt(
            math.fsum(r * r for r in residuals) / len(residuals)
        ),
        "validation": checks,
        "coverage_factor": k,
        "acceptance_passed": None
        if limit is None
        else all(abs(x["error_v"]) + x["expanded_u_v"] <= limit for x in checks),
        "physical_qualification": False,
        "limitations": [
            "uncorrelated input uncertainties assumed",
            "iterative affine errors-in-variables approximation",
            "no reference certificate or hardware verification inferred",
        ],
    }
