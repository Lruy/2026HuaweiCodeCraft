#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

struct Point {
    double x = 0.0;
    double y = 0.0;
};

struct InputData {
    int polygon1_vertex_count = 0;
    int polygon2_vertex_count = 0;
    std::vector<Point> polygon1;
    std::vector<Point> polygon2;
    std::vector<Point> test_cases;
};

struct RunnerConfig {
    std::string input_path;
    std::string output_path;
    std::string language;
    std::string solution_path;
    std::string base_name;
};

struct ChildProcess {
    pid_t pid = -1;
    FILE* to_child = nullptr;
    FILE* from_child = nullptr;
};

std::string JoinPath(const std::string& directory, const std::string& file_name)
{
    if (directory.empty() || directory == ".") {
        return file_name;
    }
    if (directory.back() == '/') {
        return directory + file_name;
    }
    return directory + "/" + file_name;
}

std::string FormatErrno(const std::string& prefix)
{
    return prefix + ": " + std::strerror(errno);
}

bool ReadInputData(const std::string& input_path, InputData& data, std::string& error)
{
    std::ifstream input(input_path.c_str());
    if (!input) {
        error = "Failed to open input file: " + input_path;
        return false;
    }

    if (!(input >> data.polygon1_vertex_count >> data.polygon2_vertex_count)) {
        error = "Failed to read polygon vertex counts from input file.";
        return false;
    }

    if (data.polygon1_vertex_count < 3 || data.polygon2_vertex_count < 3) {
        error = "Polygon vertex counts must both be at least 3.";
        return false;
    }

    data.polygon1.resize(static_cast<size_t>(data.polygon1_vertex_count));
    for (size_t i = 0; i < data.polygon1.size(); ++i) {
        if (!(input >> data.polygon1[i].x >> data.polygon1[i].y)) {
            error = "Failed to read polygon A coordinates from input file.";
            return false;
        }
    }

    data.polygon2.resize(static_cast<size_t>(data.polygon2_vertex_count));
    for (size_t i = 0; i < data.polygon2.size(); ++i) {
        if (!(input >> data.polygon2[i].x >> data.polygon2[i].y)) {
            error = "Failed to read polygon B coordinates from input file.";
            return false;
        }
    }

    int test_case_count = 0;
    if (!(input >> test_case_count)) {
        error = "Failed to read the number of test cases from input file.";
        return false;
    }

    if (test_case_count < 0) {
        error = "The number of test cases must be non-negative.";
        return false;
    }

    data.test_cases.resize(static_cast<size_t>(test_case_count));
    for (size_t i = 0; i < data.test_cases.size(); ++i) {
        if (!(input >> data.test_cases[i].x >> data.test_cases[i].y)) {
            error = "Failed to read test case coordinates from input file.";
            return false;
        }
    }

    std::string extra_token;
    if (input >> extra_token) {
        error = "Unexpected extra token in input file: " + extra_token;
        return false;
    }

    return true;
}

std::string SerializePoints(const std::vector<Point>& points)
{
    std::ostringstream output;
    output << std::fixed << std::setprecision(5);

    for (size_t i = 0; i < points.size(); ++i) {
        if (i != 0) {
            output << ' ';
        }
        output << points[i].x << ' ' << points[i].y;
    }

    return output.str();
}

bool WriteLine(FILE* stream, const std::string& line, std::string& error)
{
    if (std::fprintf(stream, "%s\n", line.c_str()) < 0) {
        error = FormatErrno("Failed to write to solution stdin");
        return false;
    }

    if (std::fflush(stream) != 0) {
        error = FormatErrno("Failed to flush solution stdin");
        return false;
    }

    return true;
}

bool ReadLine(FILE* stream, std::string& line, std::string& error)
{
    char* buffer = nullptr;
    size_t capacity = 0;
    errno = 0;

    const ssize_t read_length = ::getline(&buffer, &capacity, stream);
    if (read_length < 0) {
        if (std::feof(stream)) {
            error = "Unexpected EOF while reading solution stdout.";
        } else {
            error = FormatErrno("Failed to read solution stdout");
        }
        std::free(buffer);
        return false;
    }

    line.assign(buffer, static_cast<size_t>(read_length));
    std::free(buffer);

    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
        line.pop_back();
    }

    return true;
}

bool ParseAnswerLine(const std::string& line, Point& answer)
{
    std::istringstream input(line);
    std::string extra_token;
    if (!(input >> answer.x >> answer.y)) {
        return false;
    }
    if (input >> extra_token) {
        return false;
    }
    return true;
}

bool BuildCommand(const RunnerConfig& config, std::vector<std::string>& command, std::string& error)
{
    if (config.language == "C" || config.language == "CPP") {
        const std::string executable_path = JoinPath(config.solution_path, config.base_name);
        if (::access(executable_path.c_str(), X_OK) != 0) {
            error = "Solution executable is not accessible: " + executable_path;
            return false;
        }
        command.push_back(executable_path);
        return true;
    }

    if (config.language == "JAVA") {
        command.push_back("java");
        command.push_back("-cp");
        command.push_back(config.solution_path);
        command.push_back(config.base_name);
        return true;
    }

    if (config.language == "PYTHON") {
        const std::string script_path = JoinPath(config.solution_path, config.base_name + ".py");
        if (::access(script_path.c_str(), R_OK) != 0) {
            error = "Solution script is not readable: " + script_path;
            return false;
        }
        command.push_back("python3");
        command.push_back(script_path);
        return true;
    }

    error = "Unsupported language: " + config.language;
    return false;
}

void CloseStream(FILE*& stream)
{
    if (stream != nullptr) {
        std::fclose(stream);
        stream = nullptr;
    }
}

void CleanupChild(ChildProcess& child, bool terminate_child, int* wait_status = nullptr)
{
    CloseStream(child.to_child);
    CloseStream(child.from_child);

    if (child.pid <= 0) {
        return;
    }

    if (terminate_child) {
        ::kill(child.pid, SIGTERM);
    }

    int status = 0;
    while (::waitpid(child.pid, &status, 0) < 0) {
        if (errno != EINTR) {
            break;
        }
    }

    if (wait_status != nullptr) {
        *wait_status = status;
    }

    child.pid = -1;
}

bool StartSolution(const std::vector<std::string>& command, ChildProcess& child, std::string& error)
{
    int stdin_pipe[2] = {-1, -1};
    int stdout_pipe[2] = {-1, -1};

    if (::pipe(stdin_pipe) != 0) {
        error = FormatErrno("Fail to create stdin pipe");
        return false;
    }

    if (::pipe(stdout_pipe) != 0) {
        error = FormatErrno("Fail to create stdout pipe");
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        return false;
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        error = FormatErrno("Fail to fork solution");
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);
        ::close(stdout_pipe[1]);
        return false;
    }

    if (pid == 0) {
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);

        if (::dup2(stdin_pipe[0], STDIN_FILENO) < 0 || ::dup2(stdout_pipe[1], STDOUT_FILENO) < 0) {
            std::perror("Fail to redirect solution stdio");
            _exit(127);
        }

        ::close(stdin_pipe[0]);
        ::close(stdout_pipe[1]);

        std::vector<char*> argv;
        argv.reserve(command.size() + 1);
        for (size_t i = 0; i < command.size(); ++i) {
            argv.push_back(const_cast<char*>(command[i].c_str()));
        }
        argv.push_back(nullptr);

        ::execvp(argv[0], argv.data());
        std::perror("Fail to exec solution");
        _exit(127);
    }

    ::close(stdin_pipe[0]);
    ::close(stdout_pipe[1]);

    child.pid = pid;
    child.to_child = ::fdopen(stdin_pipe[1], "w");
    if (child.to_child == nullptr) {
        ::close(stdin_pipe[1]);
    }

    child.from_child = ::fdopen(stdout_pipe[0], "r");
    if (child.from_child == nullptr) {
        ::close(stdout_pipe[0]);
    }

    if (child.to_child == nullptr || child.from_child == nullptr) {
        error = FormatErrno("Fail to open pipe stream");
        CleanupChild(child, true);
        return false;
    }

    return true;
}

bool WriteOutputFile(const std::string& output_path,
                     const std::vector<Point>& answers,
                     long long elapsed_nanoseconds,
                     std::string& error)
{
    std::ofstream output(output_path.c_str());
    if (!output) {
        error = "Failed to open output file: " + output_path;
        return false;
    }

    output << answers.size() << '\n';
    output << std::fixed << std::setprecision(5);
    for (size_t i = 0; i < answers.size(); ++i) {
        output << answers[i].x << ' ' << answers[i].y << '\n';
    }
    output << elapsed_nanoseconds << '\n';

    return true;
}

bool WriteProtocolInputFile(const std::string& output_path, const InputData& input_data, std::string& error)
{
    std::ofstream output(output_path.c_str());
    if (!output) {
        error = "Failed to open protocol input file: " + output_path;
        return false;
    }

    output << input_data.polygon1_vertex_count << ' ' << input_data.polygon2_vertex_count << '\n';
    output << SerializePoints(input_data.polygon1) << '\n';
    output << SerializePoints(input_data.polygon2) << '\n';
    output << "OK\n";
    output << input_data.test_cases.size() << '\n';
    output << std::fixed << std::setprecision(5);
    for (size_t i = 0; i < input_data.test_cases.size(); ++i) {
        output << input_data.test_cases[i].x << ' ' << input_data.test_cases[i].y << '\n';
    }
    output << "OK\n";
    return true;
}

int ReportFailure(ChildProcess& child, const std::string& error)
{
    std::cerr << "[DebugRunner] " << error << std::endl;
    CleanupChild(child, true);
    return 1;
}

int Run(const RunnerConfig& config)
{
    InputData input_data;
    std::string error;
    if (!ReadInputData(config.input_path, input_data, error)) {
        std::cerr << "[DebugRunner] " << error << std::endl;
        return 1;
    }

    std::vector<std::string> command;
    if (!BuildCommand(config, command, error)) {
        std::cerr << "[DebugRunner] " << error << std::endl;
        return 1;
    }

    ChildProcess child;
    if (!StartSolution(command, child, error)) {
        std::cerr << "[DebugRunner] " << error << std::endl;
        return 1;
    }

    const auto start_time = std::chrono::steady_clock::now();

    std::cerr << "[DebugRunner] send polygon data to player" << std::endl;
    if (!WriteLine(child.to_child,
                   std::to_string(input_data.polygon1_vertex_count) + " "
                       + std::to_string(input_data.polygon2_vertex_count),
                   error)) {
        return ReportFailure(child, error);
    }
    if (!WriteLine(child.to_child, SerializePoints(input_data.polygon1), error)) {
        return ReportFailure(child, error);
    }
    if (!WriteLine(child.to_child, SerializePoints(input_data.polygon2), error)) {
        return ReportFailure(child, error);
    }

    std::cerr << "[DebugRunner] send OK to player after polygon data" << std::endl;
    if (!WriteLine(child.to_child, "OK", error)) {
        return ReportFailure(child, error);
    }

    std::cerr << "[DebugRunner] wait for player's preprocessing OK (no timeout)" << std::endl;
    std::string line;
    if (!ReadLine(child.from_child, line, error)) {
        return ReportFailure(child, error);
    }
    if (line != "OK") {
        return ReportFailure(child, "Expected preprocessing OK, got: " + line);
    }

    std::cerr << "[DebugRunner] player preprocessing finished" << std::endl;
    std::cerr << "[DebugRunner] send test points to player" << std::endl;
    if (!WriteLine(child.to_child, std::to_string(input_data.test_cases.size()), error)) {
        return ReportFailure(child, error);
    }
    for (size_t i = 0; i < input_data.test_cases.size(); ++i) {
        std::ostringstream test_case_line;
        test_case_line << std::fixed << std::setprecision(5) << input_data.test_cases[i].x << ' '
                       << input_data.test_cases[i].y;
        if (!WriteLine(child.to_child, test_case_line.str(), error)) {
            return ReportFailure(child, error);
        }
    }

    std::cerr << "[DebugRunner] send final OK after test data" << std::endl;
    if (!WriteLine(child.to_child, "OK", error)) {
        return ReportFailure(child, error);
    }
    CloseStream(child.to_child);

    std::cerr << "[DebugRunner] wait for player's answers (no timeout)" << std::endl;
    std::vector<Point> answers(input_data.test_cases.size());
    for (size_t i = 0; i < answers.size(); ++i) {
        if (!ReadLine(child.from_child, line, error)) {
            return ReportFailure(child, error);
        }
        if (!ParseAnswerLine(line, answers[i])) {
            std::ostringstream message;
            message << "Invalid answer format on case " << i << ": " << line;
            return ReportFailure(child, message.str());
        }
    }

    if (!ReadLine(child.from_child, line, error)) {
        return ReportFailure(child, error);
    }
    if (line != "OK") {
        return ReportFailure(child, "Expected final OK, got: " + line);
    }

    const long long elapsed_nanoseconds =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_time).count();

    if (!WriteOutputFile(config.output_path, answers, elapsed_nanoseconds, error)) {
        return ReportFailure(child, error);
    }

    int solution_status = 0;
    CleanupChild(child, false, &solution_status);

    if (!WIFEXITED(solution_status) || WEXITSTATUS(solution_status) != 0) {
        std::ostringstream message;
        message << "Solution exited abnormally with status " << solution_status;
        std::cerr << "[DebugRunner] " << message.str() << std::endl;
        return 1;
    }

    std::cerr << "[DebugRunner] received all answers" << std::endl;
    std::cerr << "[DebugRunner] solution exit status: " << WEXITSTATUS(solution_status) << std::endl;
    std::cerr << "[DebugRunner] total time " << elapsed_nanoseconds << " ns" << std::endl;
    std::cerr << "ok Finish evaluation!" << std::endl;
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc == 4 && std::string(argv[1]) == "--dump-stdin") {
        InputData input_data;
        std::string error;
        if (!ReadInputData(argv[2], input_data, error)) {
            std::cerr << "[DebugRunner] " << error << std::endl;
            return 1;
        }
        if (!WriteProtocolInputFile(argv[3], input_data, error)) {
            std::cerr << "[DebugRunner] " << error << std::endl;
            return 1;
        }
        return 0;
    }

    if (argc != 6) {
        std::cerr << "Usage: DebugRunner <input> <output> <language> <solution_path> <base_name>" << std::endl;
        std::cerr << "   or: DebugRunner --dump-stdin <input> <protocol_input_output>" << std::endl;
        return 1;
    }

    RunnerConfig config;
    config.input_path = argv[1];
    config.output_path = argv[2];
    config.language = argv[3];
    config.solution_path = argv[4];
    config.base_name = argv[5];

    return Run(config);
}
