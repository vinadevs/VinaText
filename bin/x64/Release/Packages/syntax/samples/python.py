#!/usr/bin/env python3
"""Module docstring."""
import os


@decorator
class Greeter(object):
    def __init__(self, name: str = "World") -> None:
        self.name = name  # comment

    def greet(self):
        return f"Hello, {self.name}!" if self.name else None


values = [x ** 2 for x in range(10) if x % 2 == 0]
print(0x1F, 3.14, True)
