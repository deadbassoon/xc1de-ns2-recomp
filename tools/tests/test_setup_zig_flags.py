"""Tests for the processor that tools/setup/xc1de_setup.py builds the lifted game code with."""
from __future__ import annotations

import os
import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "setup"))

import xc1de_setup as setup  # noqa: E402

FMA = "x86_64+cx16+fma"


class BuildCpuTests(unittest.TestCase):
    def cpu(self, env, variant=FMA, native="znver4", requested=None):
        with mock.patch.dict(os.environ, env), \
                mock.patch.object(setup, "cpu_variant", return_value=variant), \
                mock.patch.object(setup, "native_cpu_name", return_value=native):
            if "XC1DE_ZIG_CPU" not in env:
                os.environ.pop("XC1DE_ZIG_CPU", None)
            return setup.build_cpu("zig", requested)

    def test_default_is_this_processor(self):
        self.assertEqual(self.cpu({}), "znver4")

    def test_no_native_name_keeps_the_portable_set(self):
        self.assertEqual(self.cpu({}, native=None), FMA)

    def test_processor_without_fma_keeps_the_compat_set(self):
        self.assertEqual(self.cpu({}, variant=setup.CPU_COMPAT), setup.CPU_COMPAT)
        self.assertEqual(self.cpu({"XC1DE_ZIG_CPU": "znver4"}, variant=setup.CPU_COMPAT), setup.CPU_COMPAT)

    def test_launcher_variant_wins_over_the_detected_one(self):
        self.assertEqual(self.cpu({}, variant=FMA, requested=setup.CPU_COMPAT), setup.CPU_COMPAT)
        self.assertEqual(self.cpu({}, variant=setup.CPU_COMPAT, requested=FMA), "znver4")

    def test_overrides(self):
        self.assertEqual(self.cpu({"XC1DE_ZIG_CPU": "variant"}), FMA)
        self.assertEqual(self.cpu({"XC1DE_ZIG_CPU": "raptorlake"}), "raptorlake")


class McpuFlagTests(unittest.TestCase):
    def flag(self, cpu, native="znver4"):
        with mock.patch.object(setup, "native_cpu_name", return_value=native):
            return setup.mcpu_flag("zig", cpu)

    def test_this_processor_compiles_with_native_not_the_model_name(self):
        # -mcpu=znver4 would re-enable features zig's detection dropped (AVX-512 under a hypervisor): illegal instruction.
        self.assertEqual(self.flag("znver4"), "-mcpu=native")

    def test_other_values_are_passed_as_given(self):
        self.assertEqual(self.flag(setup.CPU_COMPAT), "-mcpu=" + setup.CPU_COMPAT)
        self.assertEqual(self.flag(FMA), "-mcpu=" + FMA)
        self.assertEqual(self.flag("raptorlake"), "-mcpu=raptorlake")
        self.assertEqual(self.flag("znver4", native=None), "-mcpu=znver4")


class NativeCpuNameTests(unittest.TestCase):
    def name(self, stdout):
        setup._NATIVE_CPU.clear()
        with mock.patch.object(setup.subprocess, "run", return_value=mock.Mock(stdout=stdout)):
            return setup.native_cpu_name("zig")

    def test_reads_the_native_cpu_name(self):
        text = '.native = .{\n    .triple = "x86_64-windows",\n    .cpu = .{\n        .name = "znver4",\n'
        self.assertEqual(self.name(text), "znver4")

    def test_generic_names_mean_none(self):
        for generic in ("x86_64", "baseline", "generic"):
            self.assertIsNone(self.name('.native = .{ .cpu = .{ .name = "%s",' % generic))

    def test_no_native_block_means_none(self):
        self.assertIsNone(self.name("nothing here"))


if __name__ == "__main__":
    unittest.main()
