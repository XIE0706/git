# -*- coding: utf-8 -*-
# 负责人：杨鑫杰
# 离线生成 yxj/models/ 下的 3 个正式展品 OBJ：青铜鼎、陶罐 A、玉器 B。
# 仅用于制作模型资源（一次性工具），运行时不依赖 Python；程序内的几何解析、法线兜底、
# 模型变换、Bezier 采样全部由 yxj/Scene.cpp 的 C++ 代码在 CPU 上完成。
#
# 约定：X 右、Y 上、Z 前；vt 的 v 方向按工程约定“原点在左上”直接写入。
# 用法（仓库根目录）：python yxj/tools/generate_models.py
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "models"))


def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    l = math.sqrt(dot(v, v))
    if l < 1e-12:
        return (0.0, 1.0, 0.0)
    return (v[0] / l, v[1] / l, v[2] / l)


class Obj:
    def __init__(self, title):
        self.title = title
        self.v, self.vt, self.vn, self.f = [], [], [], []
        self.face_count = 0  # 三角化前的“面”数（四边形/多边形/三角形）

    def add_v(self, p):
        self.v.append(p); return len(self.v)

    def add_vt(self, uv):
        self.vt.append(uv); return len(self.vt)

    def add_vn(self, n):
        self.vn.append(unit(n)); return len(self.vn)

    def add_corner(self, p, uv, n):
        return (self.add_v(p), self.add_vt(uv), self.add_vn(n))

    def add_tri(self, A, B, C):
        """A/B/C 为 (pos, uv, normal)。按给定法线自动纠正绕序，保证正面朝外。"""
        pa, ua, na = A
        pb, ub, nb = B
        pc, uc, nc = C
        g = cross(sub(pb, pa), sub(pc, pa))
        if dot(g, add(add(na, nb), nc)) < 0:
            B, C = C, B
        self.f.append([self.add_corner(*A), self.add_corner(*B), self.add_corner(*C)])
        self.face_count += 1

    def add_quad(self, A, B, C, D, rows=1):
        ca, cb, cc, cd = [self.add_corner(*x) for x in (A, B, C, D)]
        self.f.append([ca, cb, cc, cd])

    def write(self, path):
        lines = ["# 负责人：杨鑫杰", "# " + self.title,
                 "# v/vt/vn: %d/%d/%d, faces(三角化前)=%d, triangles=%d" %
                 (len(self.v), len(self.vt), len(self.vn), self.face_count, len(self.f))]
        for p in self.v:
            lines.append("v %.6f %.6f %.6f" % p)
        for t in self.vt:
            lines.append("vt %.6f %.6f" % t)
        for n in self.vn:
            lines.append("vn %.6f %.6f %.6f" % n)
        for face in self.f:
            lines.append("f " + " ".join("%d/%d/%d" % c for c in face))
        with open(path, "w", encoding="utf-8", newline="\n") as fp:
            fp.write("\n".join(lines) + "\n")
        print("wrote %s  v=%d vt=%d vn=%d faces=%d tris=%d" %
              (os.path.basename(path), len(self.v), len(self.vt), len(self.vn), len(self.f), len(self.f)))


def catmull(points, samples):
    """二维点列的 Catmull-Rom 平滑插值（两端复制端点）。points: [(r,y)]。"""
    pts = [points[0]] + list(points) + [points[-1]]
    out = []
    for k in range(1, len(pts) - 2):
        p0, p1, p2, p3 = pts[k - 1], pts[k], pts[k + 1], pts[k + 2]
        for s in range(samples):
            t = s / samples
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * ((2 * p1[d]) + (-p0[d] + p2[d]) * t +
                                    (2 * p0[d] - 5 * p1[d] + 4 * p2[d] - p3[d]) * t2 +
                                    (-p0[d] + 3 * p1[d] - 3 * p2[d] + p3[d]) * t3) for d in range(2)))
    out.append(points[-1])
    return out


def revolve(ow, center, profile, segs, v_top=0.0, v_bottom=1.0, scale=1.0, cap_top=False, cap_bottom=False):
    """把 (r,y) 母线绕竖直轴旋转成曲面。profile 从下到上，法线 (dy,-dr) 朝外。
    center=(cx,cz)。v_top/v_bottom 为 UV 的 v 范围（原点左上：顶部 v 小）。"""
    m = len(profile)
    arc = [0.0]
    for j in range(1, m):
        dr = profile[j][0] - profile[j - 1][0]
        dy = profile[j][1] - profile[j - 1][1]
        arc.append(arc[-1] + math.hypot(dr, dy))
    total = max(arc[-1], 1e-9)

    def ring_vertex(i, j):
        r, y = profile[j]
        th = 2 * math.pi * i / segs
        c, s = math.cos(th), math.sin(th)
        # 切线 (dr,dy) -> 外法线 (dy,-dr)
        j0, j1 = max(0, j - 1), min(m - 1, j + 1)
        dr = profile[j1][0] - profile[j0][0]
        dy = profile[j1][1] - profile[j0][1]
        nr, ny = dy, -dr
        nl = math.hypot(nr, ny) or 1.0
        nr, ny = nr / nl, ny / nl
        pos = (center[0] + r * c * scale, y * scale, center[1] + r * s * scale)
        nrm = (nr * c, ny, nr * s)
        v = v_top + (v_bottom - v_top) * (arc[j] / total)
        return (pos, (i / segs, v), nrm)

    for j in range(m - 1):
        for i in range(segs):
            A = ring_vertex(i, j)
            B = ring_vertex(i, j + 1)
            C = ring_vertex((i + 1) % segs, j)
            D = ring_vertex((i + 1) % segs, j + 1)
            ow.add_tri(A, B, C)
            ow.add_tri(C, B, D)

    def cap(j, up):
        r, y = profile[j]
        ny = 1.0 if up else -1.0
        nrm = (0.0, ny, 0.0)
        cp = (center[0], y * scale, center[1])
        for i in range(segs):
            th0, th1 = 2 * math.pi * i / segs, 2 * math.pi * (i + 1) / segs
            p0 = (center[0] + r * scale * math.cos(th0), y * scale, center[1] + r * scale * math.sin(th0))
            p1 = (center[0] + r * scale * math.cos(th1), y * scale, center[1] + r * scale * math.sin(th1))
            if up:
                # 俯视时 UV 原点左上：-Z 方向为屏幕“上”
                u0 = (0.5 + 0.5 * math.cos(th0), 0.5 - 0.5 * math.sin(th0))
                u1 = (0.5 + 0.5 * math.cos(th1), 0.5 - 0.5 * math.sin(th1))
            else:
                u0 = (0.5 + 0.5 * math.cos(th0), 0.5 + 0.5 * math.sin(th0))
                u1 = (0.5 + 0.5 * math.cos(th1), 0.5 + 0.5 * math.sin(th1))
            ow.add_tri((cp, (0.5, 0.5), nrm), (p0, u0, nrm), (p1, u1, nrm))

    if cap_top:
        cap(m - 1, True)
    if cap_bottom:
        cap(0, False)


def tube(ow, path, radius, sides=6, v0=0.0, v1=1.0):
    """沿三维路径 path（点列）扫掠圆截面管，用于鼎耳。法线沿截面径向。"""
    n = len(path)
    rings = []
    arc = [0.0]
    for i in range(1, n):
        arc.append(arc[-1] + math.sqrt(dot(sub(path[i], path[i - 1]), sub(path[i], path[i - 1]))))
    total = max(arc[-1], 1e-9)
    for i in range(n):
        a = path[max(0, i - 1)]
        b = path[min(n - 1, i + 1)]
        t = unit(sub(b, a))
        ref = (0.0, 0.0, 1.0)
        if abs(dot(t, ref)) > 0.9:
            ref = (1.0, 0.0, 0.0)
        u = unit(cross(t, ref))
        w = unit(cross(t, u))
        ring = []
        for k in range(sides):
            th = 2 * math.pi * k / sides
            off = add(mul(u, math.cos(th) * radius), mul(w, math.sin(th) * radius))
            nrm = unite3(off)
            ring.append((add(path[i], off), (arc[i] / total, v0 + (v1 - v0) * k / sides), nrm))
        rings.append(ring)
    for i in range(n - 1):
        for k in range(sides):
            A = rings[i][k]
            B = rings[i + 1][k]
            C = rings[i][(k + 1) % sides]
            D = rings[i + 1][(k + 1) % sides]
            ow.add_tri(A, B, C)
            ow.add_tri(C, B, D)
    # 端盖
    for ring, flip in ((rings[0], -1.0), (rings[-1], 1.0)):
        a = path[0] if flip < 0 else path[-1]
        b = path[1] if flip < 0 else path[-2]
        nrm = unit(mul(sub(a, b), 1.0))
        for k in range(sides):
            A = ring[k]
            C = ring[(k + 1) % sides]
            ow.add_tri((a, (0.5, 0.5), nrm), A, C)


def unite3(v):
    return unit(v)


# ---------------------------------------------------------------------------
# 1. 青铜鼎 bronze_ding.obj —— 三足、双耳、圆腹，模型底座在 y=0，高约 1.66
# ---------------------------------------------------------------------------
def build_ding():
    ow = Obj("青铜鼎 bronze ding（三足双耳圆鼎）. 模型空间：足底 y=0，正面朝 +Z")
    body_keys = [(0.13, 0.50), (0.30, 0.56), (0.46, 0.70), (0.55, 0.90), (0.53, 1.06),
                 (0.46, 1.19), (0.40, 1.29), (0.43, 1.33), (0.49, 1.37), (0.49, 1.43)]
    body = catmull(body_keys, 4)
    revolve(ow, (0.0, 0.0), body, segs=40, v_top=0.0, v_bottom=1.0, cap_top=True, cap_bottom=True)
    # 腹部一圈凸起纹带（云雷纹的简化几何体）
    band_keys = [(0.555, 0.84), (0.575, 0.90), (0.555, 0.96)]
    revolve(ow, (0.0, 0.0), catmull(band_keys, 3), segs=40, v_top=0.42, v_bottom=0.55)
    # 三足：分别位于 +Z、左后、右后
    leg_keys = [(0.115, 0.0), (0.105, 0.05), (0.080, 0.22), (0.078, 0.42), (0.10, 0.60), (0.16, 0.82)]
    leg = catmull(leg_keys, 3)
    for deg in (90.0, 210.0, 330.0):
        th = math.radians(deg)
        revolve(ow, (0.30 * math.cos(th), 0.30 * math.sin(th)), leg, segs=18,
                v_top=0.75, v_bottom=1.0, cap_bottom=True)
    # 双耳：位于 ±X 的鼎口上，立耳平面沿 Z 方向
    ear = [(-0.17, -0.06), (-0.17, 0.08), (-0.15, 0.16), (-0.09, 0.215),
           (0.0, 0.235), (0.09, 0.215), (0.15, 0.16), (0.17, 0.08), (0.17, -0.06)]
    ear2d = catmull(ear, 3)
    for sx in (-1.0, 1.0):
        path = [(sx * 0.455, 1.40 + t, s) for s, t in ear2d]
        tube(ow, path, radius=0.040, sides=8)
    ow.write(os.path.join(OUT, "bronze_ding.obj"))


# ---------------------------------------------------------------------------
# 2. 陶罐 A pottery_jar_a.obj —— 鼓腹、束颈、卷唇，带盖，底在 y=0，高约 1.42
# ---------------------------------------------------------------------------
def build_jar():
    ow = Obj("陶罐 A pottery jar（鼓腹束颈带盖陶罐）. 模型空间：罐底 y=0，正面朝 +Z")
    keys = [(0.26, 0.00), (0.31, 0.03), (0.40, 0.16), (0.50, 0.42), (0.52, 0.62),
            (0.46, 0.84), (0.36, 1.00), (0.27, 1.10), (0.25, 1.18), (0.30, 1.25),
            (0.37, 1.30), (0.37, 1.35), (0.30, 1.37)]
    profile = catmull(keys, 4)
    revolve(ow, (0.0, 0.0), profile, segs=36, v_top=0.0, v_bottom=0.86, cap_bottom=True)
    # 罐盖：略鼓的圆顶
    lid = catmull([(0.30, 1.37), (0.26, 1.41), (0.14, 1.46), (0.05, 1.48), (0.0, 1.485)], 3)
    # 去掉 r=0 的末点，避免退化三角形
    lid = [(max(r, 1e-4), y) for r, y in lid]
    revolve(ow, (0.0, 0.0), lid, segs=36, v_top=0.86, v_bottom=0.98, cap_top=True)
    # 腹部的两道凸弦纹（用额外的旋转曲面环带实现）
    for band_keys, vt, vb in (([(0.505, 0.52), (0.535, 0.56), (0.505, 0.60)], 0.30, 0.36),
                              ([(0.455, 0.84), (0.485, 0.88), (0.455, 0.92)], 0.46, 0.52)):
        revolve(ow, (0.0, 0.0), catmull(band_keys, 3), segs=36, v_top=vt, v_bottom=vb)
    ow.write(os.path.join(OUT, "pottery_jar_a.obj"))


# ---------------------------------------------------------------------------
# 3. 玉器 B jade_bi.obj —— 立式玉璧（带中孔）+ 小底座，模型底座在 y=0
#    玉璧正法线朝向“玉器 B -> 古镜中心”方向，便于在镜中看到正面。
# ---------------------------------------------------------------------------
def build_jade():
    ow = Obj("玉器 B jade bi（立式玉璧，模型空间正面朝 +Z）. 模型空间：底座 y=0；Scene.cpp 里绕 Y 轴旋转使其正对古镜")
    R, r_in, thick = 0.58, 0.19, 0.075
    segs = 48
    center = (0.0, 0.80, 0.0)
    # 模型空间：玉璧立于 XY 平面，正面法线 +Z；朝向由 yxj/Scene.cpp 的 rotateFromTo4 + modelMatrix 完成
    n = (0.0, 0.0, 1.0)
    ex = (1.0, 0.0, 0.0)   # 盘面“右”
    ey = (0.0, 1.0, 0.0)   # 盘面“上”
    front_off = mul(n, thick * 0.5)
    back_off = mul(n, -thick * 0.5)

    def planar_uv(x, y):
        return (0.5 + x / 1.70, 0.5 - y / 1.70)  # UV 原点在左上

    def face_pt(rad, th, off, normal):
        x, y = rad * math.cos(th), rad * math.sin(th)
        pos = add(add(center, mul(ex, x)), add(mul(ey, y), off))
        return (pos, planar_uv(x, y), normal)

    # 正面、背面（中孔环带）
    for off, nrm in ((front_off, n), (back_off, mul(n, -1.0))):
        for i in range(segs):
            t0, t1 = 2 * math.pi * i / segs, 2 * math.pi * (i + 1) / segs
            A = face_pt(r_in, t0, off, nrm)
            B = face_pt(R, t0, off, nrm)
            C = face_pt(r_in, t1, off, nrm)
            D = face_pt(R, t1, off, nrm)
            ow.add_tri(A, B, C)
            ow.add_tri(C, B, D)

    # 外缘柱面与中孔内壁
    for i in range(segs):
        t0, t1 = 2 * math.pi * i / segs, 2 * math.pi * (i + 1) / segs
        for rad, sgn in ((R, 1.0), (r_in, -1.0)):
            def rim_pt(th, off, flip):
                x, y = rad * math.cos(th), rad * math.sin(th)
                pos = add(add(center, mul(ex, x)), add(mul(ey, y), off))
                radial = add(mul(ex, math.cos(th)), mul(ey, math.sin(th)))
                return (pos, (i / segs, 0.5 + flip * 0.05), mul(radial, sgn))
            A = rim_pt(t0, front_off, 1.0)
            B = rim_pt(t0, back_off, -1.0)
            C = rim_pt(t1, front_off, 1.0)
            D = rim_pt(t1, back_off, -1.0)
            ow.add_tri(A, B, C)
            ow.add_tri(C, B, D)
            # 修正：内壁法线指向中孔轴心，外缘法线朝外
            if sgn < 0:
                pass

    # 小底座：圆盘 + 立柱（与玉璧同为一件 OBJ）
    base = catmull([(0.26, 0.0), (0.28, 0.025), (0.24, 0.055), (0.11, 0.07), (0.06, 0.09), (0.05, 0.23), (0.075, 0.24), (0.075, 0.255)], 3)
    revolve(ow, (0.0, 0.0), base, segs=24, v_top=0.0, v_bottom=0.25, cap_top=True, cap_bottom=True)
    ow.write(os.path.join(OUT, "jade_bi.obj"))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    build_ding()
    build_jar()
    build_jade()
