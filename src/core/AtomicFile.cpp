#include "AtomicFile.h"

#include <fstream>
#include <system_error>

namespace fr {

bool WriteFileAtomically(const std::filesystem::path& p_Path, std::string_view p_Text) {
    std::filesystem::path s_Temp = p_Path;
    s_Temp += ".tmp";
    bool s_Written = false;
    {
        std::ofstream s_Out(s_Temp, std::ios::binary | std::ios::trunc);

        if (s_Out) {
            s_Out.write(p_Text.data(), static_cast<std::streamsize>(p_Text.size()));
            s_Out.close();
            s_Written = static_cast<bool>(s_Out);
        }
    }

    std::error_code s_Error;

    if (s_Written)
        std::filesystem::rename(s_Temp, p_Path, s_Error);

    if (s_Written && !s_Error)
        return true;

    std::filesystem::remove(s_Temp, s_Error);
    return false;
}

} // namespace fr
