// ZEBU: analysis of curved top surfaces against the real head models (resources/zebu/heads).
#include "libslic3r/Zebu/CurvedTops.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

using namespace Slic3r::Zebu;

// A box from z = 0 to its top surface top(x, y), on a regular grid (top made of triangles, then walls and bottom).
static SimpleMesh height_box(double w, double d, double n_steps, const std::function<double(double, double)> &top_z)
{
    SimpleMesh m;
    const int n = int(n_steps);
    auto id = [&](int i, int j, int layer) { return layer * (n + 1) * (n + 1) + j * (n + 1) + i; };
    for (int layer = 0; layer < 2; ++layer)
        for (int j = 0; j <= n; ++j)
            for (int i = 0; i <= n; ++i) {
                const double x = -w / 2 + w * i / n, y = -d / 2 + d * j / n;
                m.vertices.push_back({float(x + 150), float(y + 150), float(layer == 0 ? 0. : top_z(x, y))});
            }
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            // top (counter-clockwise seen from above), bottom (clockwise)
            m.faces.push_back({id(i, j, 1), id(i + 1, j, 1), id(i + 1, j + 1, 1)});
            m.faces.push_back({id(i, j, 1), id(i + 1, j + 1, 1), id(i, j + 1, 1)});
            m.faces.push_back({id(i, j, 0), id(i + 1, j + 1, 0), id(i + 1, j, 0)});
            m.faces.push_back({id(i, j, 0), id(i, j + 1, 0), id(i + 1, j + 1, 0)});
        }
    auto wall = [&](int a0, int a1) { // a0 -> a1 along the rim, outward wall
        m.faces.push_back({a0 - (n + 1) * (n + 1), a1 - (n + 1) * (n + 1), a1});
        m.faces.push_back({a0 - (n + 1) * (n + 1), a1, a0});
    };
    for (int i = 0; i < n; ++i) {
        wall(id(i + 1, 0, 1), id(i, 0, 1));
        wall(id(i, n, 1), id(i + 1, n, 1));
        wall(id(0, i, 1), id(0, i + 1, 1));
        wall(id(n, i + 1, 1), id(n, i, 1));
    }
    return m;
}

static void report(const char *title, const std::vector<CurvedTopPatch> &patches)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("%s: %zu patch(es)\n", title, patches.size());
    for (const auto &p : patches)
        std::printf("   area %7.1f mm2  z %.2f..%.2f (%.2f mm)  slope <= %4.1f deg  clearance %+.2f mm  ok top %3.0f %%  lowest %3.0f %%  -> %s\n",
                    p.area, p.z_min, p.z_max, p.z_max - p.z_min, p.max_slope_deg, p.clearance, 100 * p.ok_fraction,
                    100 * p.ok_fraction_lower, p.printable ? "printable" : "NOT printable");
}

int main(int argc, char **argv)
{
    const std::string dir = argc > 1 ? argv[1] : "resources/zebu/heads";
    HeadUnderside     g3d;
    std::string       err;
    if (!g3d.load(dir + "/g3d-pro-360-stealthburner-eddy.json", &err)) {
        std::printf("load: %s\n", err.c_str());
        return 1;
    }
    // The file's known points (computed from the CAD): nozzle land, sock, Eddy Duo, far field.
    std::printf("head %s: h(0,0)=%.2f h(0,-6)=%.2f h(20,-10)=%.2f h(0,30)=%.2f cap=%.1f\n", g3d.name().c_str(), g3d.height(0, 0),
                g3d.height(0, -6), g3d.height(20, -10), g3d.height(0, 30), g3d.cap());
    assert(g3d.height(0, 0) < 0.05);
    assert(std::abs(g3d.height(20, -10) - 2.50) < 0.02);
    assert(g3d.height(200, 200) == g3d.cap());

    CurvedTopsParams params; // 15°, 0.4 mm margin, 4 x 0.2 mm layers

    // 1. Flat top: nothing to do.
    auto flat = analyze_curved_tops(height_box(40, 40, 40, [](double, double) { return 10.; }), g3d, params);
    report("flat 40x40 box", flat);
    assert(flat.empty());

    // 2. Gentle dome on a 30 mm square, 1.5 mm high (radius 150 mm): within the head's 2.5 mm minus the margin.
    auto small_dome = analyze_curved_tops(height_box(30, 30, 60, [](double x, double y) {
        return 10. + std::sqrt(150. * 150. - x * x - y * y) - std::sqrt(150. * 150. - 2 * 15. * 15.); }), g3d, params);
    report("dome 30 mm, R150", small_dome);
    assert(!small_dome.empty() && small_dome.front().printable);

    // 2b. On a 40 mm square it is 2.7 mm high: a few spots fail (the Eddy Duo side), so not printable as is.
    auto mid_dome = analyze_curved_tops(height_box(40, 40, 80, [](double x, double y) {
        return 10. + std::sqrt(150. * 150. - x * x - y * y) - std::sqrt(150. * 150. - 2 * 20. * 20.); }), g3d, params);
    report("dome 40 mm, R150", mid_dome);
    assert(!mid_dome.empty() && !mid_dome.front().printable && mid_dome.front().ok_fraction > 0.9);

    // 3. Same dome over 80 mm: 5.4 mm high, the Eddy Duo (2.5 mm above the nozzle) would touch it.
    auto big_dome = analyze_curved_tops(height_box(80, 80, 160, [](double x, double y) {
        return 10. + std::sqrt(150. * 150. - x * x - y * y) - std::sqrt(150. * 150. - 2 * 40. * 40.); }), g3d, params);
    report("dome 80 mm, R150", big_dome);
    assert(!big_dome.empty() && !big_dome.front().printable);

    // 4. A 25° ramp: too steep, no patch on the slope.
    auto steep = analyze_curved_tops(height_box(30, 30, 30, [](double x, double) { return 10. + std::tan(25. * M_PI / 180.) * (x + 15.); }), g3d, params);
    report("ramp 25 deg", steep);
    assert(steep.empty());

    // 5. A 10° ramp, 6 mm wide: 1.1 mm high, printable.
    auto ramp = analyze_curved_tops(height_box(6, 30, 24, [](double x, double) { return 10. + std::tan(10. * M_PI / 180.) * (x + 3.); }), g3d, params);
    report("ramp 10 deg, 6 mm", ramp);
    assert(!ramp.empty() && ramp.front().printable);

    // 6. Other objects. The dome's box is centred at (150, 150).
    auto dome30 = [](double x, double y) { return 10. + std::sqrt(150. * 150. - x * x - y * y) - std::sqrt(150. * 150. - 2 * 15. * 15.); };
    auto tower  = [](double cx, double cy, double h) {
        SimpleMesh t = height_box(10, 10, 2, [h](double, double) { return h; });
        for (auto &v : t.vertices) { v[0] += float(cx - 150.); v[1] += float(cy - 150.); }
        return t;
    };
    {
        // Far away: no change.
        Obstacles far;
        far.mesh = tower(400., 400., 40.);
        auto with_far = analyze_curved_tops(height_box(30, 30, 60, dome30), g3d, params, &far);
        report("dome 30 mm, 40 mm tower far away", with_far);
        assert(with_far.size() == small_dome.size() && with_far.front().printable &&
               std::abs(with_far.front().clearance - small_dome.front().clearance) < 1e-9);
        // A complete 40 mm tower 10 mm away (objects printed one after another): the head would hit it.
        Obstacles near;
        near.mesh        = tower(150. + 15. + 10. + 5., 150., 40.);
        near.full_height = true;
        auto with_tower  = analyze_curved_tops(height_box(30, 30, 60, dome30), g3d, params, &near);
        report("dome 30 mm, complete 40 mm tower 10 mm away", with_tower);
        assert(!with_tower.empty() && !with_tower.front().printable);
        // The same tower printed layer by layer with the dome: no higher than the dome's top when the curved layers
        // are printed, so it is like the box's own walls.
        near.full_height = false;
        auto by_layer    = analyze_curved_tops(height_box(30, 30, 60, dome30), g3d, params, &near);
        report("dome 30 mm, 40 mm tower 10 mm away printed with it", by_layer);
        assert(!by_layer.empty());
    }

    // 7. The layer printing the curved layers: the one holding the top (here a 0.25 mm first layer).
    {
        CurvedTopsParams p2 = params;
        for (double z = 0.25; z < 20.; z += 0.2)
            p2.layer_tops.push_back(z);
        auto tops = analyze_curved_tops(height_box(30, 30, 60, dome30), g3d, p2);
        assert(!tops.empty() && tops.front().print_z >= tops.front().z_max - 0.1 - 1e-6 && tops.front().print_z < tops.front().z_max + 0.1);
        std::printf("dome 30 mm: top %.2f mm, printed with the layer of top %.2f mm\n", tops.front().z_max, tops.front().print_z);
    }

    // 8. The height field of a patch: the surface's height inside, and still a height just outside its outline.
    {
        const SimpleMesh mesh = height_box(30, 30, 60, dome30);
        HeightField      field = rasterize_facets(mesh, small_dome.front().facets, 0.1, 3);
        assert(!field.empty());
        assert(std::abs(field.sample(150., 150.) - dome30(0., 0.)) < 0.01);
        assert(std::abs(field.sample(160., 145.) - dome30(10., -5.)) < 0.01);
        assert(!std::isnan(field.sample(165.02, 150.)) && !std::isnan(field.cell_height(134.98, 134.98)));
        assert(std::isnan(field.sample(170., 150.)));
    }

    // 9. Curved layers near the bed: the first layer (0.25 mm) stays whole.
    assert(curved_layers_fitting(10.0, 0.25, 0.2, 4) == 4);
    assert(curved_layers_fitting(0.6, 0.25, 0.2, 4) == 2);
    assert(curved_layers_fitting(0.5, 0.25, 0.2, 4) == 1);
    assert(curved_layers_fitting(0.3, 0.25, 0.2, 4) == 0);

    // 10. Transition steps: the curved layers covering a point, and where the planar layers stop under them.
    assert(curved_layers_at(0.1, 1.5, 4) == 1 && curved_layers_at(1.5, 1.5, 4) == 2 && curved_layers_at(4.4, 1.5, 4) == 3 &&
           curved_layers_at(50., 1.5, 4) == 4);
    // Under all 4 curved layers: up to half a layer above their bottom; under fewer: not above it.
    assert(planar_layer_kept(10., 9.3, 4, 4, 0.2) && !planar_layer_kept(10., 9.4, 4, 4, 0.2));
    assert(planar_layer_kept(10., 9.6, 2, 4, 0.2) && !planar_layer_kept(10., 9.7, 2, 4, 0.2));

    // 11. A dome cut by a groove 1.5 mm wide and 1 mm deep (an engraved top): the two halves are printed together, the
    // groove's floor stays flat (its walls are higher than it).
    {
        auto engraved = [&dome30](double x, double y) { return dome30(x, y) - (std::abs(y) < 0.75 ? 1. : 0.); };
        auto halves   = analyze_curved_tops(height_box(30, 30, 120, engraved), g3d, params);
        report("dome 30 mm with a groove", halves);
        int printable = 0, group = -2;
        for (const auto &p : halves)
            if (p.area > 300.) {
                assert(p.printable && p.group >= 0 && (group == -2 || p.group == group));
                group = p.group;
                ++printable;
            } else
                assert(!p.printable && p.group == -1);
        assert(printable == 2);
    }

    // 12. A rib 1 mm high right beside a gentle ramp: still not printable (the slope allowance is for the surface).
    {
        auto ribbed = [](double x, double) { return 10. + std::tan(5. * M_PI / 180.) * (x + 15.) + (x > 10. && x < 11. ? 1. : 0.); };
        auto with_rib = analyze_curved_tops(height_box(30, 30, 120, ribbed), g3d, params);
        report("ramp 5 deg with a 1 mm rib", with_rib);
        for (const auto &p : with_rib)
            assert(!p.printable || p.area < 40.);
    }

    // The other heads load, and the 30 mm dome against each.
    for (const char *id : {"creality-k1", "raise-k2plus-eva-sb", "zortrax-m200k"}) {
        HeadUnderside other;
        if (!other.load(dir + "/" + id + ".json", &err)) {
            std::printf("load %s: %s\n", id, err.c_str());
            return 1;
        }
        assert(other.height(0, 0) < 0.05);
        // The nozzle's cone is in the file (no hole between the tip and the heater block).
        assert(other.height(1.0, 0.) < 2. && other.height(0., -1.5) < 3.);
        report((std::string("dome 30 mm on ") + other.name()).c_str(), analyze_curved_tops(height_box(30, 30, 60, [](double x, double y) {
            return 10. + std::sqrt(150. * 150. - x * x - y * y) - std::sqrt(150. * 150. - 2 * 15. * 15.); }), other, params));
    }

    std::puts("curved tops: OK");
    return 0;
}
