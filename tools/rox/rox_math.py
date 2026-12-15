# Updated By the ROX_ENGINE
# Copyright (C) 2024 Torox Project
# Portions Copyright (C) 2013 nyan.developer@gmail.com (nya-engine)
#
# This file incorporates code from the nya-engine project, which is licensed under the MIT License.
# See the LICENSE file in the root directory for the full Rox-engine license terms.

import math


class RoxVec3:
    def __init__(self, x=0.0, y=0.0, z=0.0):
        self.x = float(x)
        self.y = float(y)
        self.z = float(z)

    def from_xyz(self, x, y, z):
        self.x = float(x)
        self.y = float(y)
        self.z = float(z)
        return self

    def __eq__(self, other):
        eps = 0.001
        if abs(self.x - other.x) > eps:
            return False
        if abs(self.y - other.y) > eps:
            return False
        if abs(self.z - other.z) > eps:
            return False
        return True

    def __add__(self, other):
        return RoxVec3(self.x + other.x, self.y + other.y, self.z + other.z)

    def __sub__(self, other):
        return RoxVec3(self.x - other.x, self.y - other.y, self.z - other.z)

    def __mul__(self, scalar):
        return RoxVec3(self.x * scalar, self.y * scalar, self.z * scalar)

    def __neg__(self):
        return RoxVec3(-self.x, -self.y, -self.z)

    def cross(self, other):
        return RoxVec3(
            self.y * other.z - self.z * other.y,
            self.z * other.x - self.x * other.z,
            self.x * other.y - self.y * other.x,
        )


class RoxQuat:
    def __init__(self, x=0.0, y=0.0, z=0.0, w=1.0):
        self.v = RoxVec3(x, y, z)
        self.w = float(w)

    def from_pyr(self, pitch, yaw, roll):
        d2r = math.pi / 180.0
        hp = pitch * 0.5 * d2r
        hy = yaw * 0.5 * d2r
        hr = roll * 0.5 * d2r

        sx = math.sin(hp)
        cx = math.cos(hp)

        sy = math.sin(hy)
        cy = math.cos(hy)

        sz = math.sin(hr)
        cz = math.cos(hr)

        self.v = RoxVec3(
            sx * cy * cz - cx * sy * sz,
            cx * sy * cz + sx * cy * sz,
            cx * cy * sz - sx * sy * cz,
        )
        self.w = cx * cy * cz + sx * sy * sz
        return self

    def __eq__(self, other):
        eps = 0.001
        if abs(self.v.x - other.v.x) > eps:
            return False
        if abs(self.v.y - other.v.y) > eps:
            return False
        if abs(self.v.z - other.v.z) > eps:
            return False
        if abs(self.w - other.w) > eps:
            return False
        return True

    def __mul__(self, other):
        q = RoxQuat()
        q.v.x = self.w * other.v.x + self.v.x * other.w + self.v.y * other.v.z - self.v.z * other.v.y
        q.v.y = self.w * other.v.y - self.v.x * other.v.z + self.v.y * other.w + self.v.z * other.v.x
        q.v.z = self.w * other.v.z + self.v.x * other.v.y - self.v.y * other.v.x + self.v.z * other.w
        q.w = self.w * other.w - self.v.x * other.v.x - self.v.y * other.v.y - self.v.z * other.v.z
        return q

    def rotate(self, v):
        return v + RoxVec3.cross(self.v, RoxVec3.cross(self.v, v) + v * self.w) * 2.0

    def rotate_inv(self, v):
        return v + RoxVec3.cross(RoxVec3.cross(v, self.v) + v * self.w, self.v) * 2.0
