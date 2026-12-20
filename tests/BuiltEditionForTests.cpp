// The host tests are built as the Randomizer; edition-specific tests name the edition they check.

#include "Edition.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}
