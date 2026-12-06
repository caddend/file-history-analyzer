#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <filesystem>
#include <algorithm>
#include <iomanip>
#include <ctime>

namespace fs = std::filesystem;

std::vector<std::string> readLines(const std::string& path) {
    std::ifstream f(path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(f, line)) lines.push_back(line);
    return lines;
}

struct DiffResult {
    int added = 0;
    int removed = 0;
};

// LCS-based diff: returns edit script as pairs (op, line)
// op: '+' added, '-' removed, ' ' unchanged
std::vector<std::pair<char, std::string>> lcsDiff(
    const std::vector<std::string>& a,
    const std::vector<std::string>& b)
{
    int m = a.size(), n = b.size();
    std::vector<std::vector<int>> dp(m + 1, std::vector<int>(n + 1, 0));
    for (int i = 1; i <= m; ++i)
        for (int j = 1; j <= n; ++j)
            dp[i][j] = (a[i-1] == b[j-1]) ? dp[i-1][j-1] + 1
                                            : std::max(dp[i-1][j], dp[i][j-1]);

    std::vector<std::pair<char, std::string>> edits;
    int i = m, j = n;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && a[i-1] == b[j-1]) {
            edits.push_back({' ', a[i-1]});
            --i; --j;
        } else if (j > 0 && (i == 0 || dp[i][j-1] >= dp[i-1][j])) {
            edits.push_back({'+', b[j-1]});
            --j;
        } else {
            edits.push_back({'-', a[i-1]});
            --i;
        }
    }
    std::reverse(edits.begin(), edits.end());
    return edits;
}

void printDiff(const std::string& nameA, const std::string& nameB,
               const std::vector<std::string>& a, const std::vector<std::string>& b,
               DiffResult& result)
{
    auto edits = lcsDiff(a, b);

    std::cout << "\n";
    std::cout << std::string(60, '=') << "\n";
    std::cout << "  diff: " << nameA << "  ->  " << nameB << "\n";
    std::cout << std::string(60, '-') << "\n";

    int lineA = 0, lineB = 0;
    bool anyChange = false;
    for (auto& [op, text] : edits) {
        if (op == ' ') { ++lineA; ++lineB; continue; }
        anyChange = true;
        if (op == '+') {
            ++lineB;
            ++result.added;
            std::cout << "  +" << std::setw(4) << lineB << " | " << text << "\n";
        } else {
            ++lineA;
            ++result.removed;
            std::cout << "  -" << std::setw(4) << lineA << " | " << text << "\n";
        }
    }
    if (!anyChange) std::cout << "  (нет изменений)\n";
    std::cout << std::string(60, '-') << "\n";
    std::cout << "  итог: +" << result.added << " строк  -" << result.removed << " строк\n";
}

std::string fileModTime(const std::string& path) {
    auto ftime = fs::last_write_time(path);
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
    std::tm* tm = std::localtime(&tt);
    char buf[20];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", tm);
    return buf;
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Использование: filediff <имя_файла> <директория_версий>\n"
                  << "Пример:        filediff config.txt ./versions\n";
        return 1;
    }

    std::string baseName = argv[1];
    fs::path dir = argv[2];

    if (!fs::is_directory(dir)) {
        std::cerr << "Ошибка: " << dir << " не является директорией\n";
        return 1;
    }

    // Collect matching version files
    std::vector<fs::path> files;
    for (auto& entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file()) continue;
        std::string fname = entry.path().filename().string();
        // Expect pattern: <baseName>_v<N>.txt  or any file containing baseName
        if (fname.find(baseName) != std::string::npos)
            files.push_back(entry.path());
    }

    if (files.size() < 2) {
        std::cerr << "Нужно минимум 2 версии файла в директории (найдено: "
                  << files.size() << ")\n";
        return 1;
    }

    std::sort(files.begin(), files.end());

    // Header
    std::cout << "\n  File Diff Utility — история изменений: " << baseName << "\n";
    std::cout << "  Версий найдено: " << files.size() << "\n";

    // Pairwise diff
    struct StatRow { std::string name, mtime; int added, removed; };
    std::vector<StatRow> stats;

    // First version — baseline
    stats.push_back({files[0].filename().string(), fileModTime(files[0].string()), 0, 0});

    for (size_t i = 1; i < files.size(); ++i) {
        auto a = readLines(files[i-1].string());
        auto b = readLines(files[i].string());
        DiffResult res;
        printDiff(files[i-1].filename().string(), files[i].filename().string(), a, b, res);
        stats.push_back({files[i].filename().string(), fileModTime(files[i].string()),
                         res.added, res.removed});
    }

    // Summary table
    std::cout << "\n" << std::string(60, '=') << "\n";
    std::cout << "  ИТОГОВАЯ ТАБЛИЦА\n";
    std::cout << std::string(60, '-') << "\n";
    std::cout << std::left
              << std::setw(22) << "  Версия"
              << std::setw(18) << "Изменён"
              << std::setw(10) << "+строк"
              << std::setw(10) << "-строк" << "\n";
    std::cout << std::string(60, '-') << "\n";
    for (auto& row : stats) {
        std::cout << std::left
                  << std::setw(22) << ("  " + row.name)
                  << std::setw(18) << row.mtime
                  << std::setw(10) << row.added
                  << std::setw(10) << row.removed << "\n";
    }
    std::cout << std::string(60, '=') << "\n\n";

    return 0;
}
