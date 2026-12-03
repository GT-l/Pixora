#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""汇总 ctest 结果到 GITHUB_ENV / GITHUB_STEP_SUMMARY，
沿用「少花点儿」流程：把 T/F/E/S 写进 artifact 名，公开 API 无需认证即可核对。"""
from __future__ import annotations

import glob
import os
import xml.etree.ElementTree as ET


def main() -> int:
    files = glob.glob("build/**/TestResults.xml", recursive=True) + glob.glob(
        "build/**/*TestResult*.xml", recursive=True
    )
    tests = failures = errors = skipped = 0
    failed_names: list[str] = []
    for path in files:
        try:
            root = ET.parse(path).getroot()
        except ET.ParseError:
            continue
        tests += int(root.get("tests", 0))
        failures += int(root.get("failures", 0))
        errors += int(root.get("errors", 0))
        skipped += int(root.get("skipped", 0))
        for case in root.iter("testcase"):
            if case.find("failure") is not None or case.find("error") is not None:
                failed_names.append(case.get("name", "?"))

    summary = "T%d-F%d-E%d-S%d" % (tests, failures, errors, skipped)
    if failed_names:
        summary += "-FAIL_" + "_".join(failed_names[:2]).replace(" ", "")[:50]
    print("UNIT TEST SUMMARY:", summary)

    env = os.environ.get("GITHUB_ENV")
    if env:
        with open(env, "a", encoding="utf-8") as f:
            f.write("TEST_SUMMARY=%s\n" % summary)
    step = os.environ.get("GITHUB_STEP_SUMMARY")
    if step:
        with open(step, "a", encoding="utf-8") as f:
            f.write("### Unit tests\n\n`%s`\n" % summary)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
