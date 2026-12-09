#include "cath_pq_schedule.h"
#if !defined(CATH_PQ_MAINNET_RELEASE) || !defined(CATH_PQ_LINK_HEIGHT)
#error "Production PQ requires an explicit immutable release height"
#endif
namespace cath_pq_schedule {
static_assert(CATH_PQ_LINK_HEIGHT > 1561 && CATH_PQ_LINK_HEIGHT < mainnet_staking_height,
              "Public PQ must activate at a new pre-staking mainnet boundary");
extern const std::uint64_t mainnet_pq_height = CATH_PQ_LINK_HEIGHT;
}
