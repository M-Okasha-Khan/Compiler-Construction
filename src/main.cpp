// main.cpp - command line driver for the Citu compiler (gcc-style interface).
//
//   citu <input.citu> [-o <output>] [-c] [-Wall] [-v] [--emit-c]
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "codegen.h"
#include "lexer.h"
#include "parser.h"
#include "sema.h"

namespace {

const char* kVersion = "1.0.0";

struct Options {
    std::string input;
    std::string output;
    bool compileOnly = false;
    bool wall = false;
    bool verbose = false;
    bool emitC = false;
};

void usage(FILE* f) {
    std::fprintf(f,
                 "Usage: citu <input.citu> [options]\n"
                 "\n"
                 "Options:\n"
                 "  -o <file>    Write the output (executable, or object file with -c) to <file>\n"
                 "  -c           Compile to an object file (.o) without linking\n"
                 "  -Wall        Enable warnings (unused variables, unreachable code, ...)\n"
                 "  -v           Verbose: show every compilation stage and the backend gcc command\n"
                 "  --emit-c     Also save the generated C code as <input-name>.c\n"
                 "  --version    Print the compiler version\n"
                 "  -h, --help   Show this help\n"
                 "\n"
                 "The default output file is a.out (or <input-name>.o with -c).\n");
}

// Removes registered files when it goes out of scope (temp C file, partial output).
struct Cleanup {
    std::vector<std::string> paths;
    ~Cleanup() {
        for (const auto& p : paths) ::unlink(p.c_str());
    }
    void add(const std::string& p) { paths.push_back(p); }
    void forget(const std::string& p) {
        for (auto it = paths.begin(); it != paths.end(); ++it)
            if (*it == p) {
                paths.erase(it);
                return;
            }
    }
};

std::string baseStem(const std::string& path) {
    size_t slash = path.find_last_of('/');
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
    return name.empty() ? "out" : name;
}

bool readFile(const std::string& path, std::string& out, std::string& err) {
    struct stat st;
    if (::stat(path.c_str(), &st) != 0) {
        err = std::strerror(errno);
        return false;
    }
    if (S_ISDIR(st.st_mode)) {
        err = "Is a directory";
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = std::strerror(errno);
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Runs a command (no shell). Returns the exit status, or -1 if it could not be run / was killed.
int runCommand(const std::vector<std::string>& args) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = ::fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    int status = 0;
    if (::waitpid(pid, &status, 0) < 0) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-h" || a == "--help") {
            usage(stdout);
            return 0;
        } else if (a == "--version") {
            std::printf("citu %s\n", kVersion);
            return 0;
        } else if (a == "-o") {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "citu: error: missing filename after '-o'\n");
                return 1;
            }
            opt.output = argv[++i];
        } else if (a.size() > 2 && a.compare(0, 2, "-o") == 0) {
            opt.output = a.substr(2);
        } else if (a == "-c") {
            opt.compileOnly = true;
        } else if (a == "-Wall") {
            opt.wall = true;
        } else if (a == "-v") {
            opt.verbose = true;
        } else if (a == "--emit-c") {
            opt.emitC = true;
        } else if (a.size() > 1 && a[0] == '-') {
            std::fprintf(stderr, "citu: error: unrecognized command-line option '%s'\n", a.c_str());
            return 1;
        } else {
            if (!opt.input.empty()) {
                std::fprintf(stderr, "citu: error: only one input file is supported ('%s' and '%s' given)\n",
                             opt.input.c_str(), a.c_str());
                return 1;
            }
            opt.input = a;
        }
    }

    if (opt.input.empty()) {
        std::fprintf(stderr, "citu: fatal error: no input files\ncompilation terminated.\n");
        return 1;
    }

    std::string source, ioErr;
    if (!readFile(opt.input, source, ioErr)) {
        std::fprintf(stderr, "citu: error: %s: %s\ncompilation terminated.\n", opt.input.c_str(), ioErr.c_str());
        return 1;
    }

    const std::string stem = baseStem(opt.input);
    if (opt.output.empty()) opt.output = opt.compileOnly ? stem + ".o" : "a.out";

    auto say = [&](const std::string& msg) {
        if (opt.verbose) std::fprintf(stderr, "citu: %s\n", msg.c_str());
    };

    Diagnostics diag(opt.input, source, opt.wall);

    // ---- stage 1: lexing, stage 2: parsing
    say("[1/5] lexing '" + opt.input + "'");
    Lexer lexer(source, diag);
    std::vector<Token> tokens = lexer.tokenize();
    say("      " + std::to_string(tokens.size()) + " tokens");

    say("[2/5] parsing");
    Parser parser(std::move(tokens), diag);
    Program prog = parser.parseProgram();
    diag.flush();
    if (diag.errorCount() > 0) {
        std::fprintf(stderr, "citu: %d error(s) found; no output produced.\n", diag.errorCount());
        return 1;
    }
    say("      " + std::to_string(prog.funcs.size()) + " function(s)");

    // ---- stage 3: semantic analysis
    say("[3/5] semantic analysis / type checking");
    Sema sema(prog, diag);
    sema.run();
    diag.flush();
    if (diag.errorCount() > 0) {
        std::fprintf(stderr, "citu: %d error(s) found; no output produced.\n", diag.errorCount());
        return 1;
    }

    // ---- stage 4: C code generation
    say("[4/5] generating C code");
    CodeGen gen;
    std::string cCode = gen.generate(prog, opt.input);

    Cleanup cleanup;
    std::string cPath;
    if (opt.emitC) {
        cPath = stem + ".c";
        std::ofstream f(cPath, std::ios::binary);
        if (!f) {
            std::fprintf(stderr, "citu: error: cannot write '%s': %s\n", cPath.c_str(), std::strerror(errno));
            return 1;
        }
        f << cCode;
        f.close();
        std::fprintf(stderr, "citu: generated C code saved to %s\n", cPath.c_str());
    } else {
        const char* tmpdir = std::getenv("TMPDIR");
        std::string tmpl = std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") + "/citu-XXXXXX.c";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back('\0');
        int fd = ::mkstemps(buf.data(), 2);
        if (fd < 0) {
            std::fprintf(stderr, "citu: error: cannot create a temporary file: %s\n", std::strerror(errno));
            return 1;
        }
        cPath = buf.data();
        cleanup.add(cPath);
        size_t off = 0;
        while (off < cCode.size()) {
            ssize_t n = ::write(fd, cCode.data() + off, cCode.size() - off);
            if (n < 0) {
                if (errno == EINTR) continue;
                std::fprintf(stderr, "citu: error: cannot write temporary file: %s\n", std::strerror(errno));
                ::close(fd);
                return 1;
            }
            off += static_cast<size_t>(n);
        }
        ::close(fd);
    }

    // ---- stage 5: backend gcc
    // Build into a temporary name and rename on success, so a failed build can
    // never leave a broken or half-written output file behind.
    const std::string tmpOut = opt.output + ".citu-tmp." + std::to_string(static_cast<long>(::getpid()));
    cleanup.add(tmpOut);

    const char* ccEnv = std::getenv("CITU_CC");
    std::string cc = (ccEnv && *ccEnv) ? ccEnv : "gcc";
    std::vector<std::string> cmd = {cc, "-std=gnu11", "-O2", "-fwrapv", "-w"};
    if (opt.compileOnly) cmd.push_back("-c");
    cmd.push_back(cPath);
    cmd.push_back("-o");
    cmd.push_back(tmpOut);

    if (opt.verbose) {
        std::string line;
        for (const auto& c : cmd) line += (line.empty() ? "" : " ") + c;
        say(std::string("[5/5] ") + (opt.compileOnly ? "compiling" : "compiling and linking") +
            " with backend: " + line);
    }

    int rc = runCommand(cmd);
    if (rc != 0) {
        if (rc == 127) {
            std::fprintf(stderr,
                         "citu: error: could not run the backend compiler '%s' "
                         "(install it with: sudo apt install gcc)\n",
                         cc.c_str());
        } else {
            std::fprintf(stderr, "citu: error: backend compiler '%s' failed (exit status %d); no output produced.\n",
                         cc.c_str(), rc);
        }
        return 1;
    }

    if (::rename(tmpOut.c_str(), opt.output.c_str()) != 0) {
        std::fprintf(stderr, "citu: error: cannot create '%s': %s\n", opt.output.c_str(), std::strerror(errno));
        return 1;
    }
    cleanup.forget(tmpOut);

    say("done: wrote " + opt.output);
    return 0;
}
