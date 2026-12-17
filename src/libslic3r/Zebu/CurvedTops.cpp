// ZEBU Slicer: curved (non-planar) top surfaces, analysis stage.
#include "CurvedTops.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <tuple>
#include <utility>

namespace Slic3r { namespace Zebu {

namespace {

constexpr double NONE = -std::numeric_limits<double>::infinity();

// A height field on a square grid covering the mesh: z of the highest surface above each cell centre.
struct Grid
{
    double              x0 { 0. }, y0 { 0. }, step { 1. };
    int                 nx { 0 }, ny { 0 };
    std::vector<double> z;

    double &at(int i, int j) { return z[size_t(j) * size_t(nx) + size_t(i)]; }
    double  at(int i, int j) const { return z[size_t(j) * size_t(nx) + size_t(i)]; }
    bool    inside(int i, int j) const { return i >= 0 && j >= 0 && i < nx && j < ny; }
};

using V3 = std::array<double, 3>;

V3 vertex(const SimpleMesh &mesh, int idx) { return {mesh.vertices[idx][0], mesh.vertices[idx][1], mesh.vertices[idx][2]}; }

// Raises the grid to the triangle's height at every cell centre inside the triangle, and at its corners.
void rasterize_max(Grid &grid, const V3 &a, const V3 &b, const V3 &c)
{
    const double d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
    for (const V3 *p : {&a, &b, &c}) {
        const int i = int(std::floor(((*p)[0] - grid.x0) / grid.step)), j = int(std::floor(((*p)[1] - grid.y0) / grid.step));
        if (grid.inside(i, j))
            grid.at(i, j) = std::max(grid.at(i, j), (*p)[2]);
    }
    if (std::abs(d) < 1e-12)
        return; // Vertical: its corners (and its neighbours) cover it.
    const double xmin = std::min({a[0], b[0], c[0]}), xmax = std::max({a[0], b[0], c[0]});
    const double ymin = std::min({a[1], b[1], c[1]}), ymax = std::max({a[1], b[1], c[1]});
    const int    i0 = std::max(0, int(std::ceil((xmin - grid.x0) / grid.step - 0.5)));
    const int    i1 = std::min(grid.nx - 1, int(std::floor((xmax - grid.x0) / grid.step - 0.5)));
    const int    j0 = std::max(0, int(std::ceil((ymin - grid.y0) / grid.step - 0.5)));
    const int    j1 = std::min(grid.ny - 1, int(std::floor((ymax - grid.y0) / grid.step - 0.5)));
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const double x  = grid.x0 + (i + 0.5) * grid.step, y = grid.y0 + (j + 0.5) * grid.step;
            const double l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d;
            const double l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d;
            const double l3 = 1. - l1 - l2;
            if (l1 >= -1e-9 && l2 >= -1e-9 && l3 >= -1e-9)
                grid.at(i, j) = std::max(grid.at(i, j), l1 * a[2] + l2 * b[2] + l3 * c[2]);
        }
}

struct UnionFind
{
    std::vector<int> parent;
    explicit UnionFind(size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0); }
    int  find(int x) { return parent[x] == x ? x : parent[x] = find(parent[x]); }
    void unite(int a, int b) { parent[find(a)] = find(b); }
};

} // namespace

double HeightField::cell_height(double x, double y) const
{
    const int i = cell_x(x), j = cell_y(y);
    return valid(i, j) ? double(at(i, j)) : std::numeric_limits<double>::quiet_NaN();
}

double HeightField::sample(double x, double y) const
{
    const double fx = (x - x0) / step - 0.5, fy = (y - y0) / step - 0.5;
    const int    i = int(std::floor(fx)), j = int(std::floor(fy));
    const double tx = fx - i, ty = fy - j;
    double sum = 0., weight = 0.;
    for (int dj = 0; dj < 2; ++dj)
        for (int di = 0; di < 2; ++di)
            if (valid(i + di, j + dj)) {
                const double w = (di ? tx : 1. - tx) * (dj ? ty : 1. - ty) + 1e-9;
                sum += w * at(i + di, j + dj);
                weight += w;
            }
    return weight > 0. ? sum / weight : std::numeric_limits<double>::quiet_NaN();
}

HeightField rasterize_facets(const SimpleMesh &mesh, const std::vector<int> &facets, double step, int extend)
{
    HeightField out;
    if (facets.empty())
        return out;
    double xmin = 1e30, ymin = 1e30, xmax = -1e30, ymax = -1e30;
    for (int f : facets)
        for (int k = 0; k < 3; ++k) {
            const auto &v = mesh.vertices[mesh.faces[f][k]];
            xmin = std::min(xmin, double(v[0])); xmax = std::max(xmax, double(v[0]));
            ymin = std::min(ymin, double(v[1])); ymax = std::max(ymax, double(v[1]));
        }
    Grid grid;
    grid.step = step;
    grid.x0   = xmin - (extend + 1) * step;
    grid.y0   = ymin - (extend + 1) * step;
    grid.nx   = int(std::ceil((xmax - grid.x0) / step)) + extend + 2;
    grid.ny   = int(std::ceil((ymax - grid.y0) / step)) + extend + 2;
    grid.z.assign(size_t(grid.nx) * size_t(grid.ny), NONE);
    for (int f : facets)
        rasterize_max(grid, vertex(mesh, mesh.faces[f][0]), vertex(mesh, mesh.faces[f][1]), vertex(mesh, mesh.faces[f][2]));
    // Grow the surface by its nearest heights, one ring of cells at a time.
    for (int ring = 0; ring < extend; ++ring) {
        std::vector<double> next = grid.z;
        for (int j = 0; j < grid.ny; ++j)
            for (int i = 0; i < grid.nx; ++i)
                if (grid.at(i, j) == NONE) {
                    double sum = 0.;
                    int    n   = 0;
                    for (int dj = -1; dj <= 1; ++dj)
                        for (int di = -1; di <= 1; ++di)
                            if ((di != 0 || dj != 0) && grid.inside(i + di, j + dj) && grid.at(i + di, j + dj) != NONE) {
                                sum += grid.at(i + di, j + dj);
                                ++n;
                            }
                    if (n > 0)
                        next[size_t(j) * size_t(grid.nx) + size_t(i)] = sum / n;
                }
        grid.z = std::move(next);
    }
    out.x0 = grid.x0;
    out.y0 = grid.y0;
    out.step = step;
    out.nx = grid.nx;
    out.ny = grid.ny;
    out.z.resize(grid.z.size());
    for (size_t k = 0; k < grid.z.size(); ++k)
        out.z[k] = grid.z[k] == NONE ? std::numeric_limits<float>::quiet_NaN() : float(grid.z[k]);
    return out;
}

int curved_layers_fitting(double z_min, double first_layer_top, double layer_height, int wanted)
{
    int n = std::max(0, wanted);
    // Same rule as CurvedTopPlan::planar_keeps(): the first layer keeps the lowest point.
    while (n > 0 && first_layer_top > z_min - n * layer_height + 0.5 * layer_height + 1e-6)
        --n;
    return n;
}

std::string head_model_path(const std::string &value, const std::string &resources_dir)
{
    if (value.find('/') != std::string::npos || value.find('\\') != std::string::npos)
        return value;
    return resources_dir + "/zebu/heads/" + value + ".json";
}

namespace {

// A patch while it is analysed: its cells on the analysis grid, with the surface's height and the distance to its
// outline.
struct PatchCells
{
    std::vector<std::pair<int, int>> cells;
    std::vector<double>              height;
    std::vector<double>              edge; // mm from the cell's centre to the patch's outline
    int                              i0 { 0 }, j0 { 0 }, i1 { -1 }, j1 { -1 }; // bounding box (cells)
    double                           z_c { 0. }; // top of the layer holding the patch's top
};

// Distance (mm) from each cell to the patch's outline: chamfer distance to the nearest cell outside, plus half a cell.
void edge_distances(PatchCells &p, double step)
{
    const int w = p.i1 - p.i0 + 3, h = p.j1 - p.j0 + 3; // one free cell around
    std::vector<double> d(size_t(w) * size_t(h), 0.);
    auto at = [&](int i, int j) -> double & { return d[size_t(j - p.j0 + 1) * size_t(w) + size_t(i - p.i0 + 1)]; };
    for (const auto &[i, j] : p.cells)
        at(i, j) = 1e30;
    const double diag = std::sqrt(2.);
    for (int pass = 0; pass < 2; ++pass)
        for (int jj = 0; jj < h; ++jj)
            for (int ii = 0; ii < w; ++ii) {
                const int j = pass == 0 ? p.j0 - 1 + jj : p.j1 + 1 - jj, i = pass == 0 ? p.i0 - 1 + ii : p.i1 + 1 - ii;
                double &v = at(i, j);
                if (v == 0.)
                    continue;
                const int s = pass == 0 ? -1 : 1;
                for (const auto &[di, dj, c] : {std::make_tuple(s, 0, 1.), std::make_tuple(0, s, 1.), std::make_tuple(s, s, diag),
                                                std::make_tuple(-s, s, diag)}) {
                    const int ni = i + di, nj = j + dj;
                    if (ni >= p.i0 - 1 && ni <= p.i1 + 1 && nj >= p.j0 - 1 && nj <= p.j1 + 1)
                        v = std::min(v, at(ni, nj) + c);
                }
            }
    p.edge.resize(p.cells.size());
    for (size_t k = 0; k < p.cells.size(); ++k)
        p.edge[k] = (at(p.cells[k].first, p.cells[k].second) - 0.5) * step;
}

} // namespace

std::vector<CurvedTopPatch> analyze_curved_tops(const SimpleMesh &mesh, const HeadUnderside &head, const CurvedTopsParams &params,
                                                const Obstacles *obstacles)
{
    std::vector<CurvedTopPatch> patches;
    if (mesh.faces.empty() || head.empty())
        return patches;
    const double cos_max = std::cos(params.max_angle_deg * M_PI / 180.);
    const double tan_max = std::tan(params.max_angle_deg * M_PI / 180.);

    // The whole mesh's top height field.
    Grid top;
    {
        double xmin = 1e30, ymin = 1e30, xmax = -1e30, ymax = -1e30;
        for (const auto &v : mesh.vertices) {
            xmin = std::min(xmin, double(v[0])); xmax = std::max(xmax, double(v[0]));
            ymin = std::min(ymin, double(v[1])); ymax = std::max(ymax, double(v[1]));
        }
        // With other objects around, the grid reaches as far as the head does, so that it sees them.
        double reach = 2. * params.grid;
        if (obstacles != nullptr && !obstacles->mesh.faces.empty())
            for (const auto &o : head.offsets_below(head.cap() + 1., params.grid, 0.))
                reach = std::max(reach, (std::max(std::abs(o.di), std::abs(o.dj)) + 1) * params.grid);
        top.step = params.grid;
        top.x0   = xmin - reach;
        top.y0   = ymin - reach;
        top.nx   = int(std::ceil((xmax + reach - top.x0) / top.step)) + 1;
        top.ny   = int(std::ceil((ymax + reach - top.y0) / top.step)) + 1;
        top.z.assign(size_t(top.nx) * size_t(top.ny), NONE);
        for (const auto &f : mesh.faces)
            rasterize_max(top, vertex(mesh, f[0]), vertex(mesh, f[1]), vertex(mesh, f[2]));
    }
    // The other objects, on the same grid (only what lies over it can come under the head).
    Grid others = top;
    std::fill(others.z.begin(), others.z.end(), NONE);
    bool has_others = false;
    if (obstacles != nullptr)
        for (const auto &f : obstacles->mesh.faces) {
            rasterize_max(others, vertex(obstacles->mesh, f[0]), vertex(obstacles->mesh, f[1]), vertex(obstacles->mesh, f[2]));
            has_others = true;
        }

    // Candidate faces: facing up, not steeper than the limit, and on top (nothing above them).
    const size_t      nf = mesh.faces.size();
    std::vector<char> candidate(nf, 0);
    std::vector<double> slope(nf, 0.), area(nf, 0.);
    for (size_t f = 0; f < nf; ++f) {
        const V3 a = vertex(mesh, mesh.faces[f][0]), b = vertex(mesh, mesh.faces[f][1]), c = vertex(mesh, mesh.faces[f][2]);
        const V3 u = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const V3 n = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-12)
            continue;
        const double nz = n[2] / len;
        slope[f]        = std::acos(std::clamp(nz, -1., 1.)) * 180. / M_PI;
        area[f]         = 0.5 * std::abs(n[2]); // Projected area.
        if (nz < cos_max)
            continue;
        const double cx = (a[0] + b[0] + c[0]) / 3., cy = (a[1] + b[1] + c[1]) / 3., cz = (a[2] + b[2] + c[2]) / 3.;
        const int    i = int(std::floor((cx - top.x0) / top.step)), j = int(std::floor((cy - top.y0) / top.step));
        if (top.inside(i, j) && cz >= top.at(i, j) - params.layer_height)
            candidate[f] = 1;
    }

    // Patches: candidates sharing a vertex (a faceted surface whose slope is close to the limit has candidates touching
    // only at a corner along its outline: they belong to the same surface).
    UnionFind uf(nf);
    {
        std::vector<int> vertex_owner(mesh.vertices.size(), -1);
        for (size_t f = 0; f < nf; ++f)
            if (candidate[f])
                for (int e = 0; e < 3; ++e) {
                    int &owner = vertex_owner[mesh.faces[f][e]];
                    if (owner < 0)
                        owner = int(f);
                    else
                        uf.unite(int(f), owner);
                }
    }
    std::map<int, size_t> patch_of_root;
    for (size_t f = 0; f < nf; ++f)
        if (candidate[f]) {
            auto [it, inserted] = patch_of_root.emplace(uf.find(int(f)), patches.size());
            if (inserted)
                patches.emplace_back();
            patches[it->second].facets.push_back(int(f));
        }

    const int    N  = std::max(1, params.curved_layers);
    const double lh = params.layer_height;

    // Width of the transition steps: beyond it, the nozzle's cone is high enough above a planar layer one layer higher
    // than the curved layer printed (with half a layer to spare), on the analysis grid (which only makes it wider).
    double step_width = params.step_width;
    if (step_width <= 0.) {
        step_width = 1.;
        for (const auto &o : head.offsets_below(1.5 * lh, params.grid, 0.))
            step_width = std::max(step_width, std::hypot(o.di, o.dj) * params.grid + 0.5 * params.grid);
    }

    // The patches worth printing curved, with their cells.
    std::vector<CurvedTopPatch> kept;
    std::vector<PatchCells>     cells;
    {
        std::vector<double> own(top.z.size(), NONE);
        for (CurvedTopPatch &patch : patches) {
            for (int f : patch.facets) {
                patch.area += area[f];
                patch.max_slope_deg = std::max(patch.max_slope_deg, slope[f]);
            }
            if (patch.max_slope_deg < params.min_angle_deg || patch.area < params.min_area)
                continue; // Flat, or too small: printed flat.
            Grid g = top;
            g.z.swap(own);
            std::fill(g.z.begin(), g.z.end(), NONE);
            for (int f : patch.facets)
                rasterize_max(g, vertex(mesh, mesh.faces[f][0]), vertex(mesh, mesh.faces[f][1]), vertex(mesh, mesh.faces[f][2]));
            PatchCells pc;
            pc.i0 = g.nx; pc.j0 = g.ny;
            patch.z_min = 1e30;
            patch.z_max = -1e30;
            for (int j = 0; j < g.ny; ++j)
                for (int i = 0; i < g.nx; ++i)
                    if (g.at(i, j) != NONE) {
                        pc.cells.emplace_back(i, j);
                        pc.height.push_back(g.at(i, j));
                        pc.i0 = std::min(pc.i0, i); pc.i1 = std::max(pc.i1, i);
                        pc.j0 = std::min(pc.j0, j); pc.j1 = std::max(pc.j1, j);
                        patch.z_min = std::min(patch.z_min, g.at(i, j));
                        patch.z_max = std::max(patch.z_max, g.at(i, j));
                    }
            g.z.swap(own);
            if (pc.cells.empty())
                continue;
            // When the curved layers are printed, the planar layers have reached z_c everywhere else: the top of the
            // layer holding the surface's top (the last one sliced below it).
            pc.z_c = std::ceil(patch.z_max / lh - 0.5 - 1e-6) * lh;
            if (!params.layer_tops.empty()) {
                auto it = std::lower_bound(params.layer_tops.begin(), params.layer_tops.end(), patch.z_max - 0.5 * lh - 1e-6);
                if (it == params.layer_tops.end())
                    continue; // No layer reaches the top: nothing to print it with.
                pc.z_c = *it;
            }
            edge_distances(pc, top.step);
            patch.step_width = step_width;
            kept.push_back(std::move(patch));
            cells.push_back(std::move(pc));
        }
    }

    // Groups: patches closer to each other than the nozzle zone.
    const int  near_cells = int(std::ceil(params.near_radius / top.step));
    UnionFind  groups(kept.size());
    for (size_t a = 0; a < kept.size(); ++a)
        for (size_t b = a + 1; b < kept.size(); ++b) {
            const PatchCells &A = cells[a], &B = cells[b];
            if (A.i0 > B.i1 + near_cells || B.i0 > A.i1 + near_cells || A.j0 > B.j1 + near_cells || B.j0 > A.j1 + near_cells)
                continue;
            bool close = false;
            for (size_t ka = 0; ka < A.cells.size() && !close; ++ka) {
                if (A.edge[ka] > top.step)
                    continue; // only the outline's cells
                for (size_t kb = 0; kb < B.cells.size() && !close; ++kb)
                    close = B.edge[kb] <= top.step &&
                            std::hypot(A.cells[ka].first - B.cells[kb].first, A.cells[ka].second - B.cells[kb].second) * top.step <
                                params.near_radius;
            }
            if (close)
                groups.unite(int(a), int(b));
        }

    // Material around the nozzle, per cell of the grid, for a group: the members' cells (height, curved layers).
    std::vector<double> member_height(top.z.size(), NONE);
    std::vector<int>    member_layers(top.z.size(), 0);
    std::vector<int>    member_of(top.z.size(), -1);
    auto idx = [&top](int i, int j) { return size_t(j) * size_t(top.nx) + size_t(i); };

    // Checks the members together; returns whether all passed, and fills their results.
    auto check = [&](const std::vector<size_t> &members) {
        double z_c = NONE, z_low = 1e30;
        for (size_t m : members) {
            z_c   = std::max(z_c, cells[m].z_c);
            z_low = std::min(z_low, kept[m].z_min);
        }
        for (size_t m : members)
            for (size_t k = 0; k < cells[m].cells.size(); ++k) {
                const size_t c = idx(cells[m].cells[k].first, cells[m].cells[k].second);
                const double h = std::min(cells[m].height[k], z_c);
                if (h >= member_height[c]) {
                    member_height[c] = h;
                    member_layers[c] = curved_layers_at(cells[m].edge[k], step_width, N);
                    member_of[c]     = int(m);
                }
            }
        // Other objects: as high as they are when complete, or capped like the object.
        auto other_object = [&](size_t c) {
            const double o = others.z[c];
            return o == NONE ? NONE : (obstacles->full_height ? o : std::min(o, z_c));
        };
        double highest = NONE;
        for (size_t c = 0; c < top.z.size(); ++c) {
            if (top.z[c] != NONE)
                highest = std::max(highest, std::min(top.z[c], z_c));
            if (has_others)
                highest = std::max(highest, other_object(c));
        }
        const auto offsets = head.offsets_below(highest - (z_low - (N - 1) * lh) + params.margin, params.grid, 0.);

        bool all_ok = true;
        for (size_t m : members) {
            const PatchCells &pc = cells[m];
            double worst_gap = 1e30;
            size_t ok_top = 0, ok_all = 0;
            for (size_t k = 0; k < pc.cells.size(); ++k) {
                const auto [pi, pj] = pc.cells[k];
                const size_t pcell  = idx(pi, pj);
                const double s      = member_height[pcell];
                const int    n      = member_layers[pcell];
                bool         cell_ok = true;
                // Curved layer `depth` layers below the surface (0: the top one), printed after the deeper ones of the
                // whole group and before the higher ones.
                for (int depth = 0; depth < n; ++depth) {
                    const double z = s - depth * lh;
                    double near_other = 1e30, far_other = 1e30, far_self = 1e30;
                    for (const auto &o : offsets) {
                        const int i = pi + o.di, j = pj + o.dj;
                        if (!top.inside(i, j))
                            continue;
                        const size_t c     = idx(i, j);
                        const double other = has_others ? other_object(c) : NONE;
                        double       mat;
                        bool         self  = false;
                        bool         riser = false;
                        if (member_layers[c] >= depth && member_layers[c] > 0) {
                            // This curved layer, or the top of the planar layers where it is the first one missing:
                            // parallel to the surface. On this patch the slope limit covers the nozzle's cone; another
                            // patch of the group may be higher (an engraving's wall), so it is checked like the rest.
                            mat  = member_height[c] - depth * lh;
                            self = other <= mat && member_of[c] == int(m);
                        } else if (member_layers[c] > 0) {
                            // A higher step: the planar layers end at the lowest curved layer there, not printed yet.
                            mat   = member_height[c] - member_layers[c] * lh;
                            riser = true;
                        } else
                            mat = top.z[c] == NONE ? NONE : std::min(top.z[c], z_c);
                        const bool object = mat != NONE && mat >= other && !riser;
                        mat = std::max(mat, other);
                        if (mat == NONE)
                            continue;
                        const double dist = std::hypot(o.di * params.grid, o.dj * params.grid);
                        const double gap  = o.height - (mat - z);
                        const bool   near = dist < params.near_radius;
                        if (self) {
                            if (!near)
                                far_self = std::min(far_self, gap);
                        } else if (near)
                            // The object's own surface next to a curved one rises no faster than the slope limit (its
                            // outline is jagged on a faceted mesh): covered by the nozzle's cone like the surface itself.
                            near_other = std::min(near_other, object ? std::max(gap, std::max(0., dist - params.grid) * tan_max - (mat - z)) : gap);
                        else
                            far_other = std::min(far_other, gap);
                    }
                    // Near the nozzle (its cone and land) nothing may be above the head (within half a layer, see
                    // CurvedTopsParams::near_radius); farther, everything stays `margin` below it.
                    const double gap = std::min({near_other + 0.5 * lh, far_other - params.margin, far_self - params.margin});
                    worst_gap = std::min(worst_gap, gap);
                    if (gap < 0.) {
                        cell_ok = false;
                        if (depth > 0)
                            break;
                    }
                    if (depth == 0 && gap >= 0.)
                        ++ok_top;
                }
                ok_all += cell_ok;
            }
            CurvedTopPatch &patch   = kept[m];
            patch.print_z           = z_c;
            patch.clearance         = worst_gap == 1e30 ? head.cap() : worst_gap;
            patch.ok_fraction       = double(ok_top) / double(pc.cells.size());
            patch.ok_fraction_lower = double(ok_all) / double(pc.cells.size());
            patch.printable         = ok_all == pc.cells.size();
            all_ok &= patch.printable;
        }
        for (size_t m : members)
            for (const auto &[i, j] : cells[m].cells) {
                member_height[idx(i, j)] = NONE;
                member_layers[idx(i, j)] = 0;
                member_of[idx(i, j)]     = -1;
            }
        return all_ok;
    };

    // Each group, leaving out the worst patch until the others pass (or none is left).
    std::map<int, std::vector<size_t>> members_of;
    for (size_t p = 0; p < kept.size(); ++p)
        members_of[groups.find(int(p))].push_back(p);
    int next_group = 0;
    for (auto &[root, members] : members_of) {
        while (!members.empty() && !check(members)) {
            auto worst = std::min_element(members.begin(), members.end(), [&kept](size_t a, size_t b) {
                const double fa = std::min(kept[a].ok_fraction, kept[a].ok_fraction_lower);
                const double fb = std::min(kept[b].ok_fraction, kept[b].ok_fraction_lower);
                return fa != fb ? fa < fb : kept[a].area < kept[b].area;
            });
            // Alone, with the others complete around it: it may still be printed curved on its own. Either way the
            // others were checked with it complete, and whatever is printed later is lower than complete.
            const size_t w = *worst;
            members.erase(worst);
            kept[w].group = check({w}) ? next_group++ : -1;
        }
        if (!members.empty()) {
            for (size_t m : members)
                kept[m].group = next_group;
            ++next_group;
        }
    }
    std::sort(kept.begin(), kept.end(), [](const CurvedTopPatch &a, const CurvedTopPatch &b) { return a.area > b.area; });
    return kept;
}

}} // namespace Slic3r::Zebu
