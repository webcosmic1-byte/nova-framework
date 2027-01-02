#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {
namespace Live {

// ============================================================
//  nova::Live::HtmlDiff — do HTML strings ka tree diff
//
//  Livewire poora HTML bhejta hai. Agar component bada hai aur sirf
//  ek number badla, to poora HTML bhejna waste hai. HtmlDiff purane
//  aur naye HTML ka tree diff nikalta hai — sirf badle hue nodes.
//
//  Usage:
//      nova::Live::HtmlDiff d = nova::Live::diffHtml(oldHtml, newHtml);
//      d.changed;                 // false = kuch nahi badla
//      d.changes.size();          // kitne changes
//      d.changes[0].kind;         // "text" / "attr" / "add" / "remove" / "replace"
//      d.changes[0].path;         // "0/2/1" (document root se child index)
//      d.changes[0].oldValue;
//      d.changes[0].newValue;
//      d.toJson();                // {"changed":true,"changes":[...]}
//      nova::Live::HtmlDiff d2 = nova::Live::HtmlDiff::fromJson(d.toJson());
//
//  Tree nova::HtmlParser se banta hai (same lenient parser jo View
//  me use hota hai). Text nodes parent ke `text` me judte hain,
//  isliye ek node ke andar text ka aana-jaana parent ke "text"
//  change ke roop me dikhta hai (exact position nahi).
//
//  wire:id / wire:snapshot / wire:name jaise attributes har update
//  par badal jaate hain — unko default me ignore kiya jaata hai
//  (ignoreWireAttributes = true), warna diff hamesha non-empty rehta.
// ============================================================

// Ek change. kind: "text" | "attr" | "add" | "remove" | "replace"
struct HtmlChange {
    std::string path;        // "0/2/1" — root "" hai
    std::string kind;
    std::string name;        // sirf kind == "attr" me attribute ka naam
    std::string oldValue;
    std::string newValue;

    Json toJson() const;
    static HtmlChange fromJson(const Json& json);
};

struct HtmlDiff {
    std::vector<HtmlChange> changes;
    bool changed = false;    // changes.empty() == !changed

    Json toJson() const;                    // {"changed":bool,"changes":[...]}
    static HtmlDiff fromJson(const Json& json);
    std::size_t size() const { return changes.size(); }
    bool empty() const { return changes.empty(); }
};

struct HtmlDiffOptions {
    // wire:* attributes (wire:id, wire:snapshot, wire:name...) diff me na aayein
    bool ignoreWireAttributes = true;
    // ek diff me max itne changes (bache hue chupchap chhod diye jaate hain)
    std::size_t maxChanges = 200;
    // true: add/remove/replace me poora node HTML bhi oldValue/newValue me
    bool includeMarkup = true;
};

// oldHtml -> newHtml ka diff. Kabhi throw nahi karta.
HtmlDiff diffHtml(const std::string& oldHtml, const std::string& newHtml,
                  const HtmlDiffOptions& options = HtmlDiffOptions());

} // namespace Live
} // namespace nova
