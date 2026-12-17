// ZEBU Slicer: curved (non-planar) top surfaces, slicing stage.
//
// For each top surface that the analysis (CurvedTops) finds printable with the printer's toolhead:
// - `layers` curved layers follow the surface. The top one covers its whole outline; each one below stops `step_width`
//   farther inside (transition steps with the planar layers). The planar layers stop under the lowest curved layer of
//   each point: the part of them above is cut out of their slices before the perimeters are made
//   (PrintObject::zebu_plan_curved_tops(), in the slicing step). Where all the curved layers cover a point, the lowest
//   one fills the steps left by the planar layers (its flow follows its thickness), elsewhere the lowest one there.
// - they are printed with the first layer reaching the top of the surface, after everything else of the object on that
//   layer (PrintObject::zebu_make_curved_tops(), Layer::zebu_curved_tops); the surfaces of a group (close to each other)
//   together: the deepest curved layer of all of them, then the next one, and so on.
// Everything here only runs with the "zebu_curved_tops" option and a toolhead model: otherwise the slicing and the
// G-code are those of a print without curved tops.
#ifndef slic3r_Zebu_CurvedTopsSlicing_hpp_
#define slic3r_Zebu_CurvedTopsSlicing_hpp_

#include <cstddef>
#include <vector>

#include "../ExPolygon.hpp"
#include "CurvedTops.hpp"

namespace Slic3r { namespace Zebu {

// One top surface printed curved, in the frame of its PrintObject's layers (x, y as the layers' polygons, z as
// Layer::print_z).
struct CurvedTopPlan
{
    ExPolygons  footprint;         // The surface seen from above (scaled).
    HeightField surface;           // Its height (mm).
    int         layers { 4 };      // Curved layers.
    double      layer_height { 0.2 };
    double      step_width { 1. }; // Transition steps (mm).
    double      z_min { 0. }, z_max { 0. };
    size_t      host_layer { 0 };  // Index in PrintObject::layers() of the layer they are printed with.
    int         group { 0 };       // Surfaces printed together, layer by layer.
    // Where the curved layer `depth` layers below the surface lies (0: the top one, the whole footprint).
    std::vector<ExPolygons> depth_footprints;

    // How many curved layers cover the point (0 outside the footprint).
    int layers_at(const Point &pt) const
    {
        auto inside = [&pt](const ExPolygons &area) {
            for (const ExPolygon &e : area)
                if (e.contains(pt, true))
                    return true;
            return false;
        };
        int n = 0;
        while (n < int(depth_footprints.size()) && inside(depth_footprints[size_t(n)]))
            ++n;
        return n;
    }
    // Whether a planar layer of top `print_z` is kept under the point of a surface of height s covered by n curved
    // layers.
    bool planar_keeps(double s, double print_z, int n) const { return planar_layer_kept(s, print_z, n, layers, layer_height); }
};

}} // namespace Slic3r::Zebu

#endif
