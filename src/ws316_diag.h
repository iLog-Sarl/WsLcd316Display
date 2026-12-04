// Outils de diagnostic de l'écran (facultatifs).
//
// L'écran RGB est alimenté par une interruption (sur le cœur qui a créé le
// panneau, le cœur 1 sous Arduino) qui remplit ses tampons de rebond depuis la
// PSRAM. Deux mesures aident à régler une dalle :
//  - latency_probe_* : un minuteur matériel à 4 kHz sur ce cœur mesure l'intervalle
//    réel entre deux de ses interruptions ; un écart révèle un blocage (section
//    critique, opération flash, interruption longue, dont celle de l'écran) ;
//  - measure_bounce_copy : durée d'une recopie PSRAM → SRAM d'un tampon de rebond,
//    à comparer à display::bounce_budget_us() (temps que l'écran met à le consommer).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ws316::diag {

struct LatencyStats {
    uint32_t max_gap_us;  // plus long intervalle observé (nominal : 250 µs)
    uint32_t late;        // intervalles > kLateUs
};

constexpr uint32_t kLateUs = 800;

// À appeler depuis le cœur à surveiller (setup() : cœur 1) ; l'interruption y est allouée.
bool latency_probe_start();

// Statistiques depuis l'appel précédent (remises à zéro).
LatencyStats latency_take();

struct CopyStats {
    uint32_t min_us, avg_us, max_us;
    bool ok;  // false si la mémoire manquait
};

// Recopie `bytes` octets de PSRAM (lus hors cache) vers la SRAM, `runs` fois.
// Le minimum est le coût réel ; la moyenne et le maximum incluent les
// interruptions et les tâches plus prioritaires.
CopyStats measure_bounce_copy(size_t bytes, int runs = 30);

}  // namespace ws316::diag
