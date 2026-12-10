import pytest
from security import is_secret

@pytest.mark.parametrize("text, expected", [
    ("HelloWorld123!", True),
    ("README.md", False),
    ("192.168.1.100", False),
    ("my-project-v1.2", False),
    ("K7#mP9!qR2", True),
    ("Tavallinen teksti", False),
])
def test_secret_detection(text, expected):
    assert is_secret(text) == expected