"""Validate time evidence and the rendered catalog without running reference engines."""

from collections import Counter
import re
import unittest

import site_coverage as coverage
import site_dates as dates


class DateCoverageTest(unittest.TestCase):
    def test_missing_and_repeated_cases(self):
        report = dates.load("results.json")
        report["results"]["zoneinfo"][1] = report["results"]["zoneinfo"][0]
        with self.assertRaisesRegex(ValueError, "duplicate"):
            dates.checked_results(report)
        report = dates.load("results.json")
        del report["results"]["iso8601"]
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            dates.checked_results(report)

    def test_no_invented_passes(self):
        rows = list(dates.inventory("python", {}))
        self.assertEqual(Counter(k for k, v in rows), {"calendar": 217, "python-time": 54, "python-zoneinfo": 10})
        self.assertTrue(all(v[1] == "untested" for k, v in rows))
        with self.assertRaises(ValueError):
            list(dates.inventory("python", {"stdlib.time.fake": {}}))
        with self.assertRaises(ValueError):
            list(dates.inventory("typescript", {"library/Date": {"status": "pass", "cases": []}}))

    def test_python_runtime_evidence(self):
        results = dates.load("python-results.json")
        rows = list(dates.inventory("python", results))
        self.assertEqual(len(results), 281)
        self.assertEqual(Counter(k for k, v in rows if v[1] == "pass"),
                         {"calendar": 217, "python-time": 54, "python-zoneinfo": 10})
        for case in {name for row in results.values() for name in row["cases"]}:
            self.assertTrue(any((root / (case + ".py")).is_file() for root in
                                (dates.DATA, dates.DATA.parent / "python/programs")), case)

    def test_type_and_execution_evidence(self):
        rows = dates.load("typescript-results.json")
        self.assertEqual(411, len(rows))
        self.assertEqual(428, sum(len(v["runtime"]) for v in rows.values()))
        self.assertEqual(340, sum(len(v["cases"]) - len(v["runtime"]) for v in rows.values()))
        self.assertEqual(13, sum(not v["runtime"] for v in rows.values()))
        rows["library/Date"]["runtime"].append("unrecorded")
        with self.assertRaises(ValueError):
            list(dates.inventory("typescript", rows))

    def test_library_evidence(self):
        js = dates.load("js_libraries_inventory.json")
        py = dates.load("python_libraries.json")
        rows = list(dates.library_inventory(js, py))
        self.assertEqual(len(rows), 1065)
        self.assertEqual(Counter(k for k, row in rows if row[1] == "pass"), {
            "date-fns-api": 250, "dayjs-api": 40, "luxon-api": 293,
            "dateutil-api": 148, "pendulum-api": 334,
        })
        js["dayjs"]["checks"]["invented"] = 1
        with self.assertRaises(ValueError):
            list(dates.library_inventory(js, py))
        del js["dayjs"]["checks"]["invented"]
        py["members"]["dateutil.easter"] = {"status": "pass", "cases": []}
        with self.assertRaises(ValueError):
            list(dates.library_inventory(js, py))

    def test_catalog(self):
        index = (dates.SITE / "coverage.html").read_text()
        section = index.split('id="time">', 1)[1].split("</section>", 1)[0]
        self.assertEqual(
            set(re.findall(r'id="([\w-]+)-card"', section)), set(coverage.GROUPS["time"][1])
        )
        self.assertEqual(len(coverage.GROUPS["time"][1]), 33)
        for key, title, _, _, scope, _, entries, counts in dates.panels():
            with self.subTest(key=key):
                detail = (dates.SITE / "coverage" / (key + ".html")).read_text()
                self.assertIn(f"{counts[0]} / {len(entries)} passed", " ".join(detail.split()))
                self.assertIn(f'href="/coverage/{key}"', section)
                self.assertEqual(detail.count('<th scope="row">'), len(entries))
                for state, n in zip(dates.STATES, counts):
                    self.assertEqual(f'id="{key}-{state}"' in detail, n > 0)
        snapshot = coverage.read_snapshot("datetime")["datetime"]
        self.assertEqual(len(snapshot["features"]), 103)
        self.assertTrue(all(feature["status"] == "pass" for feature in snapshot["features"]))
