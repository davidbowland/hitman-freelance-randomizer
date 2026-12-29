#include "Seed.h"

namespace fr {

const char* SeedSourceName(SeedSource source) {
    switch (source) {
        case SeedSource::Live: return "live";
        case SeedSource::Generated: return "generated";
        case SeedSource::Persisted: return "persisted";
        case SeedSource::Fallback: return "fallback (seed not yet known)";
        case SeedSource::Drawn: return "drawn for this mission";
    }
    return "unknown";
}

} // namespace fr
