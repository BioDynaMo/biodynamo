#ifndef FESTIVE_SIMULATION_H_
#define FESTIVE_SIMULATION_H_

#include <algorithm>
#include <array>
#include <cmath>
#include "biodynamo.h"
#include "neuroscience/neuroscience.h"

namespace bdm {

constexpr real_t kTreeHeight = 180.0;
constexpr real_t kBaseRadius = 70.0;
constexpr real_t kStarCenterZ = kTreeHeight + 12.0;
constexpr real_t kStarMaxRadius = 22.0;

// Tiered conifer envelope r(z, theta):
// 6 distinct flared pine tiers + 7 staggered radial bough lobes per tier.
inline real_t MaxTreeRadius(real_t z, real_t theta) {
  real_t h = std::clamp(z / kTreeHeight, 0.0, 1.0);
  constexpr real_t kTiers = 6.0;
  real_t tier_pos = h * kTiers;
  real_t tier_idx = std::floor(tier_pos);
  real_t tier_phase = tier_pos - tier_idx;  // 0 at tier base, 1 at tier top

  // Wide flare at the base of each tier, tucking inward toward the next tier
  real_t tier_flare = 0.72 + 0.28 * (1.0 - tier_phase);
  // Staggered branch lobes around the circumference
  real_t bough_lobe = 0.86 + 0.14 * std::cos(7.0 * theta + tier_idx * 1.15);

  return kBaseRadius * (1.0 - 0.92 * h) * tier_flare * bough_lobe;
}

// Custom cell carrying a categorical scalar for ParaView coloring:
// 0 = Needle (Pine green), 1 = Shimmer (Cyan), 2 = Ornament (Ruby red), 3 = Star (Amber gold)
class FestiveCell : public Cell {
  BDM_AGENT_HEADER(FestiveCell, Cell, 1);

 public:
  FestiveCell() {}
  explicit FestiveCell(const Real3& pos) : Base(pos) {}

  void Initialize(const NewAgentEvent& event) override {
    Base::Initialize(event);
    if (auto* mother = dynamic_cast<FestiveCell*>(event.existing_agent)) {
      color_id_ = mother->color_id_;
    }
  }

  int color_id_ = 0;
};

// Behavior 1: Dynamic clustering, repulsion, morphogenetic homing & contact-inhibited growth.
// Scattered progenitors funnel inward, cluster into bumpy pine boughs via short-range
// cohesion + mechanical repulsion, and divide until local density saturates.
struct TreeMorphogenesis : public Behavior {
  BDM_BEHAVIOR_HEADER(TreeMorphogenesis, Behavior, 1);

  TreeMorphogenesis() { AlwaysCopyToNew(); }

  void Run(Agent* agent) override {
    auto* cell = bdm_static_cast<FestiveCell*>(agent);
    if (cell->color_id_ >= 2) return;  // Ornaments & star cells use dedicated rules

    auto* sim = Simulation::GetActive();
    auto* rng = sim->GetRandom();
    auto* ctxt = sim->GetExecutionContext();
    auto* rm = sim->GetResourceManager();
    const uint64_t step = sim->GetScheduler()->GetSimulatedSteps();

    const Real3 p = cell->GetPosition();
    const real_t r = std::hypot(p[0], p[1]);
    const real_t theta = std::atan2(p[1], p[0]);
    const real_t max_r = MaxTreeRadius(p[2], theta);

    // Inspect local neighborhood for clustering (cohesion) & crowding repulsion
    struct NeedleForces : public Functor<void, Agent*, real_t> {
      const FestiveCell* self;
      Real3 self_pos;
      real_t self_r;
      int local_needles = 0;
      Real3 cohesion = {0.0, 0.0, 0.0};
      Real3 repel = {0.0, 0.0, 0.0};

      NeedleForces(const FestiveCell* s, const Real3& pos, real_t rad)
          : self(s), self_pos(pos), self_r(rad) {}

      void operator()(Agent* neighbor, real_t sq_dist) override {
        if (neighbor == self || sq_dist < 1e-6) return;
        auto* other = dynamic_cast<FestiveCell*>(neighbor);
        if (!other || other->color_id_ == 3) return;

        real_t dist = std::sqrt(sq_dist);
        real_t min_sep = self_r + 0.5 * other->GetDiameter();
        Real3 diff = other->GetPosition() - self_pos;
        Real3 unit = diff / dist;

        local_needles++;
        if (dist < min_sep * 0.98) {
          // Soft local repulsion to unpack dense clumps into plump boughs
          real_t overlap = (min_sep - dist) / min_sep;
          repel -= unit * (0.65 * overlap);
        } else if (dist < 15.0 && other->color_id_ <= 1) {
          // Short-range homotypic cohesion so loose needles cluster onto boughs
          cohesion += unit * 0.045;
        }
      }
    };

    NeedleForces nf(cell, p, 0.5 * cell->GetDiameter());
    ctxt->ForEachNeighbor(nf, *cell, 256.0);  // search radius = 16.0

    Real3 disp = nf.cohesion + nf.repel;

    // Conical morphogenetic potential: funnel scattered cloud into tiered silhouette
    if (r > max_r && r > 1e-3) {
      real_t pull = std::min(1.6, 0.22 * (r - max_r));
      disp[0] -= (p[0] / r) * pull;
      disp[1] -= (p[1] / r) * pull;
    } else if (nf.local_needles > 9 && r > 1e-3 && r < 0.92 * max_r) {
      // Gentle outward pressure from crowded core so outer bough tips fill out
      disp[0] += (p[0] / r) * 0.28;
      disp[1] += (p[1] / r) * 0.28;
    }

    // Keep needles vertically bounded inside the tree
    if (p[2] < 4.0) disp[2] += 0.35 * (4.0 - p[2]);
    if (p[2] > kTreeHeight - 4.0) disp[2] -= 0.35 * (p[2] - (kTreeHeight - 4.0));

    // Tiny exploratory jitter early on so clustering settles organically
    if (step < 110) {
      disp[0] += rng->Uniform(-0.18, 0.18);
      disp[1] += rng->Uniform(-0.18, 0.18);
      disp[2] += rng->Uniform(-0.12, 0.12);
    }

    // Cap single-step displacement for smooth animation
    real_t dnorm = disp.Norm();
    if (dnorm > 2.2) disp = disp * (2.2 / dnorm);
    cell->UpdatePosition(disp);

    // Contact-inhibited proliferation to fill out all 6 tiers cleanly
    if (step < 125 && r < max_r && p[2] >= 4.0 && p[2] < kTreeHeight - 4.0 &&
        nf.local_needles < 9 && rm->GetNumAgents() < 3200) {
      cell->ChangeVolume(420.0);
      if (cell->GetDiameter() > 7.4) {
        auto* daughter = bdm_static_cast<FestiveCell*>(cell->Divide());
        if (rng->Uniform() < 0.18) {
          daughter->color_id_ = 1;  // Cyan shimmer
          daughter->SetDiameter(7.6);
        } else {
          daughter->color_id_ = 0;  // Pine needle
          daughter->SetDiameter(6.3);
        }
      }
    }
  }
};

// Behavior 2: Differential surface sorting + mutual lateral repulsion for red ornaments.
// Ornaments start mixed inside the cloud, migrate to the outer tips of the pine boughs,
// and repel one another to self-organize into evenly spaced baubles.
struct OrnamentSorting : public Behavior {
  BDM_BEHAVIOR_HEADER(OrnamentSorting, Behavior, 1);

  OrnamentSorting() { AlwaysCopyToNew(); }

  void Run(Agent* agent) override {
    auto* cell = bdm_static_cast<FestiveCell*>(agent);
    auto* sim = Simulation::GetActive();
    auto* ctxt = sim->GetExecutionContext();

    const Real3 p = cell->GetPosition();
    const real_t r = std::max(std::hypot(p[0], p[1]), 1e-3);
    const real_t theta = std::atan2(p[1], p[0]);
    const real_t target_r = 0.98 * MaxTreeRadius(p[2], theta);

    // Repel nearby red ornaments so baubles distribute evenly across the tree
    struct OrnamentRepel : public Functor<void, Agent*, real_t> {
      const FestiveCell* self;
      Real3 self_pos;
      Real3 push = {0.0, 0.0, 0.0};

      OrnamentRepel(const FestiveCell* s, const Real3& pos)
          : self(s), self_pos(pos) {}

      void operator()(Agent* neighbor, real_t sq_dist) override {
        if (neighbor == self || sq_dist < 1e-6) return;
        auto* other = dynamic_cast<FestiveCell*>(neighbor);
        if (!other || other->color_id_ != 2) return;
        real_t dist = std::sqrt(sq_dist);
        if (dist < 30.0) {
          Real3 away = (self_pos - other->GetPosition()) / dist;
          push += away * (0.9 * (30.0 - dist) / 30.0);
        }
      }
    };

    OrnamentRepel rep(cell, p);
    ctxt->ForEachNeighbor(rep, *cell, 900.0);  // search radius = 30.0

    Real3 disp = rep.push;
    // Pull radially onto the outer bough surface
    real_t radial_err = target_r - r;
    real_t radial_step = std::clamp(0.18 * radial_err, -1.6, 1.6);
    disp[0] += (p[0] / r) * radial_step;
    disp[1] += (p[1] / r) * radial_step;

    // Keep ornaments in the decorated vertical band
    if (p[2] < 12.0) disp[2] += 0.35 * (12.0 - p[2]);
    if (p[2] > kTreeHeight - 18.0) disp[2] -= 0.35 * (p[2] - (kTreeHeight - 18.0));

    real_t dnorm = disp.Norm();
    if (dnorm > 2.0) disp = disp * (2.0 / dnorm);
    cell->UpdatePosition(disp);
  }
};

// Behavior 3: Clean helical garlands wrapping around the tiered cone surface.
// Main ribbons keep distinct diameters (2.4 = cyan, 3.0 = pale gold) so ParaView can
// color them separately; occasional side twigs drop to diameter 1.55 and taper out cleanly,
// preventing exponential hairball clumping at the apex.
struct HelicalGarland : public Behavior {
  BDM_BEHAVIOR_HEADER(HelicalGarland, Behavior, 1);

  HelicalGarland() { AlwaysCopyToNew(); }

  void Run(Agent* agent) override {
    auto* sim = Simulation::GetActive();
    const uint64_t step = sim->GetScheduler()->GetSimulatedSteps();
    if (step < 35) return;  // Let the tree boughs cluster first before garlands climb

    auto* neurite = bdm_static_cast<neuroscience::NeuriteElement*>(agent);
    if (!neurite->IsTerminal()) return;

    const Real3 p = neurite->GetPosition();
    const real_t d = neurite->GetDiameter();

    // Short decorative side twigs: grow outward briefly, taper, and stop (no re-branching)
    if (d < 1.85) {
      if (d <= 1.05) return;
      Real3 twig_dir = neurite->GetSpringAxis();
      real_t tn = twig_dir.Norm();
      if (tn > 1e-4) twig_dir = twig_dir / tn;
      neurite->ElongateTerminalEnd(10.0, twig_dir);
      neurite->SetDiameter(d * 0.93);
      return;
    }

    // Main garland stops cleanly below the golden star
    if (p[2] > kTreeHeight * 0.88) return;

    auto* rng = sim->GetRandom();
    const real_t r = std::max(std::hypot(p[0], p[1]), 1e-3);
    const real_t theta = std::atan2(p[1], p[0]);
    const real_t target_r = MaxTreeRadius(p[2], theta) + 3.0;

    // Normalized helical tangent hugging the outer tiered cone
    real_t radial_corr = std::clamp(0.32 * (target_r - r), -0.6, 0.6);
    Real3 dir = {
        (-p[1] / r) + (p[0] / r) * radial_corr,
        ( p[0] / r) + (p[1] / r) * radial_corr,
        0.34
    };
    real_t norm = dir.Norm();
    if (norm > 1e-5) dir = dir / norm;

    neurite->ElongateTerminalEnd(15.0, dir);

    // Sparse decorative twigs on lower/mid tree; main ribbon preserves its color diameter
    if (p[2] < kTreeHeight * 0.72 && rng->Uniform() < 0.018) {
      auto branches = neurite->Bifurcate();
      branches[0]->SetDiameter(d);      // Main ribbon keeps its diameter (2.4 or 3.0)
      branches[1]->SetDiameter(1.55);   // Side twig tapers out cleanly
    }
  }
};

// Behavior 4: Apical golden starburst bounded by strict Euclidean distance from star center.
struct StarBurst : public Behavior {
  BDM_BEHAVIOR_HEADER(StarBurst, Behavior, 1);

  StarBurst() { AlwaysCopyToNew(); }

  void Run(Agent* agent) override {
    auto* sim = Simulation::GetActive();
    const uint64_t step = sim->GetScheduler()->GetSimulatedSteps();
    if (step < 75) return;  // Star blooms once the tree reaches full height

    auto* neurite = bdm_static_cast<neuroscience::NeuriteElement*>(agent);
    if (!neurite->IsTerminal()) return;

    const Real3 center = {0.0, 0.0, kStarCenterZ};
    const Real3 rel = neurite->GetPosition() - center;
    const real_t dist = rel.Norm();
    if (dist >= kStarMaxRadius) return;

    Real3 dir = neurite->GetSpringAxis();
    real_t n = dir.Norm();
    if (n > 1e-5) dir = dir / n;
    neurite->ElongateTerminalEnd(10.0, dir);
    // Gentle taper while staying > 3.2 so ParaView maps all star rays to amber gold
    if (neurite->GetDiameter() > 3.35) {
      neurite->SetDiameter(neurite->GetDiameter() * 0.992);
    }
  }
};

inline int Simulate(int argc, const char** argv) {
  auto set_param = [](Param* param) {
    param->random_seed = 2026;
    param->bound_space = Param::BoundSpaceMode::kOpen;
    param->export_visualization = true;
    param->visualization_interval = 2;
    param->visualize_agents["FestiveCell"] = {"diameter_", "color_id_"};
    param->visualize_agents["NeuronSoma"] = {"diameter_"};
    param->visualize_agents["NeuriteElement"] = {"diameter_", "actual_length_",
                                                 "spring_axis_"};
  };

  neuroscience::InitModule();
  Simulation sim(argc, argv, set_param);
  auto* rm = sim.GetResourceManager();
  auto* rng = sim.GetRandom();

  // 1. Seed scattered progenitor cloud (clustering + division fills the tiered pine cone)
  for (int i = 0; i < 420; ++i) {
    // Area-weighted z distribution so the wider base starts well populated
    real_t u = rng->Uniform(0.0, 1.0);
    real_t z = kTreeHeight * (1.0 - std::sqrt(1.0 - u * 0.96));
    real_t theta = rng->Uniform(0.0, 2.0 * Math::kPi);
    // Start loosely dispersed up to 1.45x cone radius so clustering dynamics are clearly visible
    real_t max_r = MaxTreeRadius(z, theta);
    real_t r = max_r * 1.45 * std::sqrt(rng->Uniform(0.0, 1.0));

    auto* cell = new FestiveCell({r * std::cos(theta), r * std::sin(theta), z});
    cell->SetDiameter(6.3);
    cell->SetAdherence(0.4);
    cell->color_id_ = (rng->Uniform() < 0.16) ? 1 : 0;
    cell->AddBehavior(new TreeMorphogenesis());
    rm->AddAgent(cell);
  }

  // 2. Seed 42 red ornaments mixed inside the cloud (they migrate outward & space themselves)
  for (int i = 0; i < 42; ++i) {
    real_t u = rng->Uniform(0.04, 0.90);
    real_t z = kTreeHeight * (1.0 - std::sqrt(1.0 - u));
    real_t theta = rng->Uniform(0.0, 2.0 * Math::kPi);
    real_t r = 0.6 * MaxTreeRadius(z, theta) * std::sqrt(rng->Uniform(0.0, 1.0));

    auto* bauble = new FestiveCell({r * std::cos(theta), r * std::sin(theta), z});
    bauble->SetDiameter(10.5);
    bauble->color_id_ = 2;
    bauble->AddBehavior(new OrnamentSorting());
    rm->AddAgent(bauble);
  }

  // 3. Seed 2 opposing helical garlands at the lower rim:
  //    Garland 0: diameter 2.4 (cyan), Garland 1: diameter 3.0 (pale gold)
  const std::array<real_t, 2> garland_diam = {2.4, 3.0};
  for (int i = 0; i < 2; ++i) {
    real_t theta = i * Math::kPi;
    real_t z0 = 10.0 + i * 8.0;
    real_t r0 = MaxTreeRadius(z0, theta) + 3.0;
    auto* soma = new neuroscience::NeuronSoma(
        {r0 * std::cos(theta), r0 * std::sin(theta), z0});
    soma->SetDiameter(3.0);
    rm->AddAgent(soma);

    Real3 init_dir = {-std::sin(theta), std::cos(theta), 0.34};
    init_dir = init_dir / init_dir.Norm();
    auto* tip = soma->ExtendNewNeurite(init_dir);
    tip->SetDiameter(garland_diam[i]);
    tip->AddBehavior(new HelicalGarland());
  }

  // 4. Seed golden apical star core (color_id_ = 3) + 12 crisp radiating neurite spikes
  auto* star_core = new FestiveCell({0.0, 0.0, kStarCenterZ});
  star_core->SetDiameter(15.0);
  star_core->color_id_ = 3;
  rm->AddAgent(star_core);

  auto* star_soma = new neuroscience::NeuronSoma({0.0, 0.0, kStarCenterZ});
  star_soma->SetDiameter(14.0);
  rm->AddAgent(star_soma);

  // 1 top spike + upper ring (5) + equatorial/slightly lower ring (6)
  std::vector<Real3> star_dirs;
  star_dirs.push_back({0.0, 0.0, 1.0});
  for (int i = 0; i < 5; ++i) {
    real_t a = i * 2.0 * Math::kPi / 5.0;
    star_dirs.push_back({0.78 * std::cos(a), 0.78 * std::sin(a), 0.62});
  }
  for (int i = 0; i < 6; ++i) {
    real_t a = (i + 0.5) * 2.0 * Math::kPi / 6.0;
    star_dirs.push_back({0.98 * std::cos(a), 0.98 * std::sin(a), -0.18});
  }
  for (auto dir : star_dirs) {
    dir = dir / dir.Norm();
    auto* ray = star_soma->ExtendNewNeurite(dir);
    ray->SetDiameter(4.0);
    ray->AddBehavior(new StarBurst());
  }

  sim.GetScheduler()->Simulate(175);
  return 0;
}

}  // namespace bdm

#endif  // FESTIVE_SIMULATION_H_
