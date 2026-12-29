#include "UnreadFile.h"

namespace fr {

std::filesystem::path UnreadPath(const std::filesystem::path& p_Path) {
    std::filesystem::path s_Path = p_Path;
    s_Path += ".unread";
    return s_Path;
}

UnreadMove MoveUnreadAside(const std::filesystem::path& p_Path, std::error_code& p_Error) {
    std::filesystem::rename(p_Path, UnreadPath(p_Path), p_Error);

    if (!p_Error)
        return UnreadMove::Moved;

    return p_Error == std::errc::no_such_file_or_directory ? UnreadMove::Missing : UnreadMove::Failed;
}

} // namespace fr
