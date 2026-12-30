import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("calibrate_zones", ROOT / "tools/calibrate_zones.py")
calibrate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(calibrate)
import importlib.util as import_util
validator_spec = import_util.spec_from_file_location("validate_config", ROOT / "tools/validate_config.py")
validator = import_util.module_from_spec(validator_spec)
validator_spec.loader.exec_module(validator)


class PolygonCalibrationTests(unittest.TestCase):
    def test_repository_example_configuration_is_consistent(self):
        self.assertEqual(validator.validate(ROOT),(1,2))

    def test_valid_convex_polygon(self):
        self.assertTrue(calibrate.valid_polygon([(0, 0), (10, 0), (10, 10), (0, 10)]))

    def test_duplicate_and_zero_area_polygons_are_rejected(self):
        self.assertFalse(calibrate.valid_polygon([(0, 0), (10, 0), (10, 0), (0, 10)]))
        self.assertFalse(calibrate.valid_polygon([(0, 0), (5, 0), (10, 0)]))

    def test_self_intersection_including_collinear_touch_is_rejected(self):
        self.assertFalse(calibrate.valid_polygon([(0, 0), (10, 10), (0, 10), (10, 0)]))
        self.assertFalse(calibrate.valid_polygon([(0, 0), (10, 0), (5, 0), (5, 10)]))


if __name__ == "__main__":
    unittest.main()
