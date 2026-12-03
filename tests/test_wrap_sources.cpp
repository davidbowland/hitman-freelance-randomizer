#include "doctest.h"

// On-screen text never breaks inside a word: ImGui's own wrapping (TextWrapped, a text wrap position, and
// CalcTextSizeA or AddText given a wrap width) can move the last letters of a word to the next line, so src/ wraps
// with fr::WrapWords instead (WrappedText.h in a window, WrappedDrawText.h on a draw list). This scans src/ for
// ImGui's wrapping.

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

// p_Source with its comments and the contents of its string and character literals blanked out (the quotes stay),
// so a parenthesis or comma inside them is not code. Line breaks stay.
std::string CodeOnly(std::string_view p_Source) {
    std::string s_Out(p_Source);
    size_t i = 0;

    while (i < s_Out.size()) {
        if (s_Out.compare(i, 2, "//") == 0) {
            while (i < s_Out.size() && s_Out[i] != '\n')
                s_Out[i++] = ' ';
        }
        else if (s_Out.compare(i, 2, "/*") == 0) {
            const size_t s_End = s_Out.find("*/", i + 2);
            const size_t s_Stop = s_End == std::string::npos ? s_Out.size() : s_End + 2;

            for (; i < s_Stop; ++i)
                if (s_Out[i] != '\n')
                    s_Out[i] = ' ';
        }
        else if (s_Out[i] == '"' || s_Out[i] == '\'') {
            const char s_Quote = s_Out[i++];

            while (i < s_Out.size() && s_Out[i] != s_Quote && s_Out[i] != '\n') {
                if (s_Out[i] == '\\' && i + 1 < s_Out.size())
                    s_Out[i++] = ' ';

                s_Out[i++] = ' ';
            }

            ++i;
        }
        else {
            ++i;
        }
    }

    return s_Out;
}

std::string Trim(std::string_view p_Text) {
    const size_t s_Begin = p_Text.find_first_not_of(" \t\r\n");

    if (s_Begin == std::string_view::npos)
        return {};

    const size_t s_End = p_Text.find_last_not_of(" \t\r\n");
    return std::string(p_Text.substr(s_Begin, s_End - s_Begin + 1));
}

// The top-level arguments of the call whose '(' is at p_Open in p_Code (CodeOnly), trimmed.
std::vector<std::string> CallArgs(std::string_view p_Code, size_t p_Open) {
    std::vector<std::string> s_Args;
    int s_Depth = 0;
    size_t s_Start = p_Open + 1;

    for (size_t i = p_Open; i < p_Code.size(); ++i) {
        const char c = p_Code[i];

        if (c == '(' || c == '[' || c == '{') {
            ++s_Depth;
        }
        else if (c == ')' || c == ']' || c == '}') {
            if (--s_Depth == 0) {
                const std::string s_Last = Trim(p_Code.substr(s_Start, i - s_Start));

                if (!s_Last.empty() || !s_Args.empty())
                    s_Args.push_back(s_Last);

                break;
            }
        }
        else if (c == ',' && s_Depth == 1) {
            s_Args.push_back(Trim(p_Code.substr(s_Start, i - s_Start)));
            s_Start = i + 1;
        }
    }

    return s_Args;
}

bool IsZero(const std::string& p_Arg) {
    return p_Arg == "0" || p_Arg == "0.0f" || p_Arg == "0.f" || p_Arg == "0.0" || p_Arg == "0.0F";
}

bool IsIdentChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Each call in p_Source that wraps with ImGui, as "line N: what".
std::vector<std::string> ImGuiWraps(std::string_view p_Source) {
    const std::string s_Code = CodeOnly(p_Source);
    std::vector<std::string> s_Out;

    const auto s_LineOf = [&](size_t p_Pos) {
        size_t s_Line = 1;

        for (size_t i = 0; i < p_Pos; ++i)
            s_Line += s_Code[i] == '\n';

        return s_Line;
    };

    // Each call to p_Name (a whole identifier followed by '('): its arguments to p_Check, which says what is wrong.
    const auto s_Scan = [&](std::string_view p_Name, auto&& p_Check) {
        for (size_t s_Pos = s_Code.find(p_Name); s_Pos != std::string::npos;
             s_Pos = s_Code.find(p_Name, s_Pos + p_Name.size())) {
            if (s_Pos > 0 && IsIdentChar(s_Code[s_Pos - 1]))
                continue;

            size_t s_Open = s_Pos + p_Name.size();

            while (s_Open < s_Code.size() && (s_Code[s_Open] == ' ' || s_Code[s_Open] == '\n'))
                ++s_Open;

            if (s_Open >= s_Code.size() || s_Code[s_Open] != '(')
                continue;

            const std::string s_Problem = p_Check(CallArgs(s_Code, s_Open));

            if (!s_Problem.empty())
                s_Out.push_back("line " + std::to_string(s_LineOf(s_Pos)) + ": " + s_Problem);
        }
    };

    s_Scan("TextWrapped",
           [](const std::vector<std::string>&) { return std::string("ImGui::TextWrapped (use WrappedTextAvail)"); });
    // -1 turns wrapping off (WrappedText pushes it so a wrap position around it does not wrap its lines again).
    s_Scan("PushTextWrapPos", [](const std::vector<std::string>& p_Args) {
        return p_Args.size() == 1 && (p_Args[0] == "-1.0f" || p_Args[0] == "-1")
                   ? std::string()
                   : std::string("PushTextWrapPos (use WrappedText)");
    });
    // ImFont::CalcTextSizeA(size, max_width, wrap_width, text_begin, ...).
    s_Scan("CalcTextSizeA", [](const std::vector<std::string>& p_Args) {
        return p_Args.size() >= 3 && !IsZero(p_Args[2])
                   ? std::string("CalcTextSizeA with a wrap width (use WrapForFont)")
                   : std::string();
    });
    // ImDrawList::AddText(font, font_size, pos, col, text_begin, text_end, wrap_width, ...).
    s_Scan("AddText", [](const std::vector<std::string>& p_Args) {
        return p_Args.size() >= 7 && !IsZero(p_Args[6]) ? std::string("AddText with a wrap width (use AddWrappedLines)")
                                                        : std::string();
    });

    return s_Out;
}

} // namespace

TEST_CASE("wrap sources: ImGuiWraps finds ImGui's wrapping and nothing else") {
    CHECK(ImGuiWraps("ImGui::TextWrapped(\"%s\", s);").size() == 1);
    CHECK(ImGuiWraps("ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);").size() == 1);
    CHECK(ImGuiWraps("ImGui::PushTextWrapPos(-1.0f);").empty());
    CHECK(ImGuiWraps("f->CalcTextSizeA(s, FLT_MAX, w, a, b).y;").size() == 1);
    CHECK(ImGuiWraps("f->CalcTextSizeA(s, FLT_MAX, 0.0f, a, b).y;").empty());
    CHECK(ImGuiWraps("d->AddText(f, s, ImVec2(x, y), c, a,\n    b, w);").size() == 1);
    CHECK(ImGuiWraps("d->AddText(f, s, ImVec2(x, y), c, a, b);").empty());
    CHECK(ImGuiWraps("d->AddText(f, s, ImVec2(x, y), c, a, b, 0.0f, nullptr);").empty());
    CHECK(ImGuiWraps("d->AddText(ImVec2(x, y), c, \"a, b, c, d, e, f, g\");").empty());
    // In a comment, a string, or as part of another name, it is not a call.
    CHECK(ImGuiWraps("// ImGui::TextWrapped(s) can break inside a word\nWrappedTextAvail(s);").empty());
    CHECK(ImGuiWraps("/* PushTextWrapPos(100) */ Log(\"TextWrapped(x)\");").empty());
    CHECK(ImGuiWraps("MyTextWrapped(s); AddTextLine(a, b, c, d, e, f, g);").empty());
    CHECK(ImGuiWraps("a;\nb;\nImGui::TextWrapped(s);") == std::vector<std::string> {"line 3: ImGui::TextWrapped "
                                                                                    "(use WrappedTextAvail)"});
}

TEST_CASE("wrap sources: src/ never wraps text with ImGui, which can break inside a word") {
    const std::filesystem::path s_Root = FR_REPO_ROOT;
    std::vector<std::string> s_Found;
    int s_Files = 0;

    for (const auto& s_Entry : std::filesystem::recursive_directory_iterator(s_Root / "src")) {
        const std::filesystem::path& s_Path = s_Entry.path();

        if (!s_Entry.is_regular_file() || (s_Path.extension() != ".cpp" && s_Path.extension() != ".h"))
            continue;

        std::ifstream s_In(s_Path, std::ios::binary);
        std::stringstream s_Text;
        s_Text << s_In.rdbuf();
        ++s_Files;

        for (const std::string& s_Problem : ImGuiWraps(s_Text.str()))
            s_Found.push_back(std::filesystem::relative(s_Path, s_Root).generic_string() + " " + s_Problem);
    }

    REQUIRE(s_Files > 0);

    std::string s_All;

    for (const std::string& s_Problem : s_Found)
        s_All += "\n  " + s_Problem;

    CHECK_MESSAGE(s_Found.empty(), "ImGui wrapping in src/ (wrap with fr::WrapWords):" << s_All);
}
