// ============================================================
//  nova-tpl — HTML template (@cpp blocks wala) ko .cpp me badalta hai
//
//  Usage:
//      nova-tpl views/home.nova -o build/home_tpl.cpp
//      nova-tpl views/home.nova -o home_tpl.cpp -n myapp -f renderHome
//      nova-tpl views/home.nova                      (stdout par)
// ============================================================

#include <cstdio>
#include <string>
#include <vector>

#include <nova/File/FileSystem.hpp>
#include <nova/View/CppTemplate.hpp>

namespace {

void printUsage()
{
    std::printf(
        "nova-tpl — nova::CppTemplate compiler\n"
        "\n"
        "Usage:\n"
        "  nova-tpl <template.html> [options]\n"
        "\n"
        "Options:\n"
        "  -o <file>       output .cpp file (default: stdout)\n"
        "  -n <namespace>  generated namespace (default: file path se)\n"
        "  -f <function>   function name (default: render)\n"
        "  --no-prologue   #include / helper lines mat likho\n"
        "  --no-line-directives  #line directives mat likho\n"
        "  -h, --help      ye help\n"
        "\n"
        "Template me:\n"
        "  {{ $x }}         value (HTML-escaped)\n"
        "  {!! $x !!}       value (raw)\n"
        "  {{-- note --}}   comment\n"
        "  @cpp{ ... }      C++ code — andar 'out', 'data', 'esc()', 'str()' milte hain\n");
}

} // namespace

int main(int argc, char** argv)
{
    std::string input;
    std::string output;
    std::string ns;
    std::string function = "render";
    bool noPrologue = false;
    bool noLineDirectives = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        }
        if (arg == "-o" && i + 1 < argc) {
            output = argv[++i];
        } else if (arg == "-n" && i + 1 < argc) {
            ns = argv[++i];
        } else if (arg == "-f" && i + 1 < argc) {
            function = argv[++i];
        } else if (arg == "--no-prologue") {
            noPrologue = true;
        } else if (arg == "--no-line-directives") {
            noLineDirectives = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::fprintf(stderr, "nova-tpl: pata nahi chala option: %s\n", arg.c_str());
            return 2;
        } else if (input.empty()) {
            input = arg;
        } else {
            std::fprintf(stderr, "nova-tpl: ek hi template de sakte ho\n");
            return 2;
        }
    }

    if (input.empty()) {
        printUsage();
        return 2;
    }

    nova::CppTemplateOptions options;
    options.functionName = function;
    options.sourceName = input;
    options.namespaceName = ns.empty() ? nova::CppTemplate::namespaceFromPath(input) : ns;
    options.includePrologue = !noPrologue;
    options.lineDirectives = !noLineDirectives;

    try {
        const std::string code = nova::CppTemplate::compileFileToCpp(input, options);
        if (output.empty()) {
            std::fwrite(code.data(), 1, code.size(), stdout);
        } else {
            nova::FileSystem::writeAll(output, code);
            std::printf("nova-tpl: %s -> %s\n", input.c_str(), output.c_str());
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "nova-tpl: %s\n", e.what());
        return 1;
    }
    return 0;
}
