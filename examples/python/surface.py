#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
#
# SPDX-License-Identifier: 0BSD

"""Write and read an x3p file from Python with ctypes, the module of the
standard library that calls C functions. Nothing but the shared library
libx3pio is needed.

    surface.py [path/to/libx3pio.so] [file.x3p]

The library is also found through the environment variable X3PIO_LIBRARY, or
by name if it is installed. The program writes a surface of 64 by 48 z coordinates
as floats, reads it back, and prints what it finds.
"""

import ctypes
import math
import os
import sys
from array import array
from ctypes import (
    POINTER,
    Structure,
    byref,
    c_bool,
    c_char_p,
    c_double,
    c_int,
    c_size_t,
    c_ssize_t,
    c_void_p,
)
from ctypes.util import find_library

# The values of the enumerations of <x3pio/types.h>.
X3PIO_OK = 0
X3PIO_FLOAT = 2
X3PIO_DOUBLE = 3
X3PIO_VIEW = 1


class Axis(Structure):
    """x3pio_axis: how the file stores one coordinate."""

    _fields_ = [("incremental", c_bool), ("type", c_int), ("increment", c_double)]


class Transformation(Structure):
    """x3pio_transformation: the pose of the view in the global system."""

    _fields_ = [("rotation", c_double * 9), ("offset", c_double * 3)]


class Info(Structure):
    """x3pio_info: the description of a file."""

    _fields_ = [
        ("revision", c_int),
        ("feature", c_int),
        ("size", c_size_t * 3),
        ("axes", Axis * 3),
        ("transformation", Transformation),
        ("metadata", c_void_p),
    ]


class Channel(Structure):
    """x3pio_channel: one number per point in the memory of the program."""

    _fields_ = [("data", c_void_p), ("type", c_int), ("stride", c_ssize_t * 3)]


class Buffers(Structure):
    """x3pio_buffers: the channels of a read or a write."""

    _fields_ = [("x", Channel), ("y", Channel), ("z", Channel), ("valid", Channel)]


def load_library(argument):
    """Loads the shared library and declares the functions that are used."""
    candidates = [argument, os.environ.get("X3PIO_LIBRARY"), find_library("x3pio")]
    path = next((name for name in candidates if name), None)
    if path is None:
        sys.exit("libx3pio was not found: give its path or set X3PIO_LIBRARY")
    lib = ctypes.CDLL(path)

    def declare(name, restype, *argtypes):
        function = getattr(lib, name)
        function.restype = restype
        function.argtypes = argtypes

    handle = c_void_p
    declare("x3pio_surface", Info, c_size_t, c_size_t, c_double, c_double, c_int)
    declare(
        "x3pio_create_file",
        c_int,
        c_char_p,
        POINTER(Info),
        c_void_p,
        POINTER(handle),
        POINTER(c_char_p),
    )
    declare("x3pio_write", c_int, handle, c_int, POINTER(Buffers), c_size_t)
    declare("x3pio_finish", c_int, handle)
    declare("x3pio_writer_message", c_char_p, handle)
    declare("x3pio_writer_close", None, handle)
    declare(
        "x3pio_open_file",
        c_int,
        c_char_p,
        c_void_p,
        POINTER(handle),
        POINTER(c_char_p),
    )
    declare("x3pio_reader_info", POINTER(Info), handle)
    declare("x3pio_read", c_int, handle, c_int, c_void_p, POINTER(Buffers))
    declare("x3pio_reader_message", c_char_p, handle)
    declare("x3pio_reader_close", None, handle)
    return lib


def check(status, message=b""):
    if status != X3PIO_OK:
        text = message.decode() if message else f"status {status}"
        raise RuntimeError(text)


def z_channel(numbers, type_):
    """Buffers with the z coordinates bound to an array, packed."""
    buffers = Buffers()
    address, _ = numbers.buffer_info()
    buffers.z.data = address
    buffers.z.type = type_
    return buffers


def write_surface(lib, path, columns, rows, heights):
    """Writes the z coordinates, a run along u after the other, in metres."""
    # A surface of floats: the points lie 1 micrometre apart.
    info = lib.x3pio_surface(columns, rows, 1e-6, 1e-6, X3PIO_FLOAT)
    writer = c_void_p()
    message = c_char_p()
    check(
        lib.x3pio_create_file(
            path.encode(), byref(info), None, byref(writer), byref(message)
        ),
        message.value,
    )
    try:
        buffers = z_channel(heights, X3PIO_FLOAT)
        status = lib.x3pio_write(writer, X3PIO_VIEW, byref(buffers), len(heights))
        check(status, lib.x3pio_writer_message(writer))
        check(lib.x3pio_finish(writer), lib.x3pio_writer_message(writer))
    finally:
        lib.x3pio_writer_close(writer)


def read_surface(lib, path):
    """Returns the columns, the rows and the z coordinates as doubles."""
    reader = c_void_p()
    message = c_char_p()
    check(
        lib.x3pio_open_file(path.encode(), None, byref(reader), byref(message)),
        message.value,
    )
    try:
        # The description is available when the file is open: the program
        # allocates the buffer and the library fills it.
        size = lib.x3pio_reader_info(reader).contents.size
        heights = array("d", bytes(8 * size[0] * size[1] * size[2]))
        buffers = z_channel(heights, X3PIO_DOUBLE)
        status = lib.x3pio_read(reader, X3PIO_VIEW, None, byref(buffers))
        check(status, lib.x3pio_reader_message(reader))
        return size[0], size[1], heights
    finally:
        lib.x3pio_reader_close(reader)


def main(arguments):
    lib = load_library(arguments[0] if arguments else None)
    path = arguments[1] if len(arguments) > 1 else "surface_python.x3p"
    columns, rows = 64, 48
    heights = array(
        "f",
        (
            1e-6 * math.sin(0.2 * x) * math.cos(0.15 * y)
            for y in range(rows)
            for x in range(columns)
        ),
    )
    write_surface(lib, path, columns, rows, heights)
    read_columns, read_rows, read = read_surface(lib, path)
    print(f"{read_columns} x {read_rows} points, z from {min(read):g} m to {max(read):g} m")
    same = read_columns == columns and read_rows == rows and list(read) == list(heights)
    print("the z coordinates are the ones that were written" if same else "the z coordinates differ")
    return 0 if same else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
