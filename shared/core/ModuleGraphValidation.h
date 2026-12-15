#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ModuleGraph {
enum class Error : uint8_t { None, InvalidId, DuplicateId, MissingRequired, Cycle };
struct Result { Error error; uint8_t module; uint8_t dependency; };
struct Edge { uint8_t id; bool optional; };
struct Node { uint8_t id; bool present; const Edge* edges; size_t edgeCount; };

// Pure compile-time-capable graph check. IDs are nonzero and below idLimit.
template<size_t N>
constexpr Result validate(const Node (&nodes)[N], uint8_t idLimit) {
    bool placed[N] = {};
    for (size_t i = 0; i < N; ++i) {
        const auto& n = nodes[i];
        if (!n.present) continue;
        if (!n.id || n.id >= idLimit) return {Error::InvalidId, n.id, 0};
        for (size_t j = 0; j < i; ++j)
            if (nodes[j].present && nodes[j].id == n.id) return {Error::DuplicateId, n.id, 0};
        for (size_t d = 0; d < n.edgeCount; ++d) {
            const auto e = n.edges[d];
            if (!e.id || e.id >= idLimit) return {Error::InvalidId, n.id, e.id};
            bool found = false;
            for (const auto& candidate : nodes) if (candidate.present && candidate.id == e.id) found = true;
            if (!found && !e.optional) return {Error::MissingRequired, n.id, e.id};
        }
    }
    for (size_t pass = 0; pass < N; ++pass) {
        bool progress = false;
        for (size_t i = 0; i < N; ++i) {
            if (!nodes[i].present || placed[i]) continue;
            bool ready = true;
            for (size_t d = 0; d < nodes[i].edgeCount; ++d)
                for (size_t j = 0; j < N; ++j)
                    if (nodes[j].present && nodes[j].id == nodes[i].edges[d].id && !placed[j]) ready = false;
            if (ready) { placed[i] = true; progress = true; }
        }
        if (!progress) break;
    }
    for (size_t i = 0; i < N; ++i)
        if (nodes[i].present && !placed[i]) return {Error::Cycle, nodes[i].id, 0};
    return {Error::None, 0, 0};
}
}
