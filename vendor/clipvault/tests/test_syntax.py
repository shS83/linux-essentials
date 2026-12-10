import pytest
from syntax import detect_syntax


@pytest.mark.parametrize("shebang, expected", [
    ("#!/bin/bash", "Bash"),
    ("#!/usr/bin/env bash", "Bash"),
    ("#!/usr/bin/env -S bash", "Bash"),
    ("#!/usr/bin/python3", "Python"),
    ("#!/usr/bin/env python3", "Python"),
    ("#!/usr/bin/env python3.15", "Python"),
])
def test_shebang_detection(shebang, expected):
    lexer = detect_syntax(shebang + "\nprint('test')")
    assert lexer.name == expected