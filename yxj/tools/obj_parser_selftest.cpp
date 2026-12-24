// 负责人：杨鑫杰
// 文件：yxj/tools/obj_parser_selftest.cpp
// 仅用于离线自测 OBJ“面 + 角点属性”解析与模型变换（不属于 Museum.sln，不参与程序运行）。
// 编译（仓库根目录，VS 开发者命令行）：
//   cl /nologo /utf-8 /std:c++17 /EHsc /I mzj\shared /Fe:yxj_selftest.exe yxj\tools\obj_parser_selftest.cpp
// 运行（仓库根目录）：yxj_selftest.exe
#include "../Scene.cpp"

#include <windows.h>
#include <cstdio>
#include <fstream>
#include <iostream>

using namespace museum;

static int failures = 0;
static void expect(bool ok, const char* what) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << what << "\n";
    if (!ok) ++failures;
}

int main() {
    SetConsoleOutputCP(CP_UTF8);

    // 1) 极小 OBJ 测试输入：仅验证解析流程，不是正式展品
    ObjMesh mesh;
    std::string error;
    const bool ok = loadObj("yxj/tools/testdata/minimal_formats.obj", mesh, error);
    expect(ok, "loadObj 解析混合格式最小测试 OBJ");
    if (!ok) std::cout << "  error: " << error << "\n";
    expect(mesh.positions.size() == 13, "v 数量 = 13");
    expect(mesh.texcoords.size() == 4, "vt 数量 = 4");
    expect(mesh.normals.size() == 1, "vn 数量 = 1");
    expect(mesh.faces.size() == 5, "原始面数量 = 5（含 1 个四边形、1 个负索引面）");

    ObjStats stats;
    std::vector<Triangle> tris = expandObj(mesh, 42, identity4(), stats);
    expect(stats.triangles == 6, "四边形扇形三角化后三角形总数 = 6");
    expect(stats.missingUv == 9, "缺省 UV 角点数 = 9（v//vn 3 + v 3 + 负索引 3）");
    expect(stats.fallbackNormals == 9, "缺失法线兜底角点数 = 9（v/vt 3 + v 3 + 负索引 3）");
    bool allUnit = true, allMat = true;
    for (const Triangle& t : tris) {
        allMat = allMat && t.material == 42;
        const Vertex* vs[3] = {&t.a, &t.b, &t.c};
        for (const Vertex* v : vs) {
            const float len = std::sqrt(dot(v->normal, v->normal));
            allUnit = allUnit && std::abs(len - 1.0f) < 1.e-4f;
        }
    }
    expect(allMat, "展开后的三角形带材质编号 42");
    expect(allUnit, "所有顶点法线已归一化（含缺失法线兜底）");

    // 2) 多边形三角化保持角点属性：第一个面（四边形）-> 2 个三角形，角点 UV 依次 (0,0)(1,0)(1,1)(0,1)
    expect(tris.size() >= 2 && std::abs(tris[0].a.uv.x) < 1.e-6f && std::abs(tris[0].b.uv.x - 1.0f) < 1.e-6f
           && std::abs(tris[0].c.uv.y - 1.0f) < 1.e-6f, "四边形首三角形保留角点 UV (0,0)(1,0)(1,1)");
    expect(tris.size() >= 6 && std::abs(tris[5].a.pos.z - 3.0f) < 1.e-6f, "负索引面解析到 z=3 的三个顶点");

    // 3) 非法索引应被拒绝
    {
        const char* badPath = "yxj_bad_index_test.obj";
        std::ofstream f(badPath);
        f << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 99\n";
        f.close();
        ObjMesh bad;
        std::string err;
        expect(!loadObj(badPath, bad, err), "越界索引 (f 1 2 99) 被拒绝并报告错误");
        std::remove(badPath);
    }

    // 4) 模型变换：点变换 + 非均匀缩放下的法线逆转置
    {
        const Mat4 M = modelMatrix(Vec3{1.0f, 2.0f, 3.0f}, Vec3{2.0f, 1.0f, 1.0f}, rotateAxis4(Vec3{0, 1, 0}, PI * 0.5f));
        const Vec3 p = transformPoint(M, {1.0f, 0.0f, 0.0f});
        // 先缩放 (1,0,0)->(2,0,0)，绕 Y 转 90° -> (0,0,-2)，再平移 -> (1,2,1)
        expect(std::abs(p.x - 1.0f) < 1.e-5f && std::abs(p.y - 2.0f) < 1.e-5f && std::abs(p.z - 1.0f) < 1.e-5f,
               "transformPoint：缩放(2,1,1)+绕Y转90°+平移(1,2,3) => (1,2,1)");
        const Vec3 n = transformNormal(M, unit(Vec3{1.0f, 1.0f, 0.0f}));
        // 逆转置：A^{-1}^T n ∝ (nx/2, ny, nz) = (0.5,1,0)/sqrt(1.25)；再绕 Y 转 90° -> (0, 1, -0.5)/sqrt(1.25)
        const float inv = 1.0f / std::sqrt(1.25f);
        expect(std::abs(n.x) < 1.e-5f && std::abs(n.y - inv) < 1.e-5f && std::abs(n.z + 0.5f * inv) < 1.e-5f,
               "transformNormal：非均匀缩放使用逆转置");
    }

    std::cout << (failures == 0 ? "ALL PASS\n" : "SOME FAILED\n");
    return failures == 0 ? 0 : 1;
}
