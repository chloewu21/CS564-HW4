// An interactive SQL shell for trying out your executors.
//
// Usage:
//
//   ./shell                  start an interactive session
//   ./shell --tpch           load the TPC-H tables, then start a session
//   ./shell < queries.sql    run the statements in a file
//   ./shell -f queries.sql   run a file, then start a session
//
// Run ./shell --help for the list of possible options.

#include <unistd.h>

#include <fstream>
#include <iostream>
#include <memory>
#include <string>

#include "database/database.h"
#include "database/tpch.h"
#include "storage/clock_buffer_manager.h"
#include "storage/lru_buffer_manager.h"

using namespace minirel;

namespace {

void print_usage() {
  std::cout
      << "Usage: shell [options]\n"
         "  --buffer-manager=lru|clock  replacement policy to use (default: lru)\n"
         "  --frames=N                  number of frames in the buffer pool (default: 64)\n"
         "  -f FILE                     run the SQL statements in FILE first\n"
         "  --tpch[=DIR]                load the TPC-H tables first, from DIR\n"
         "                              (default: the tpch-data directory)\n"
         "  --help                      print this message\n"
         "\n"
         "Statements end with a semicolon. Other commands:\n"
         "  \\d      list the tables\n"
         "  \\stats  print the buffer manager's statistics\n"
         "  \\q      quit\n";
}

void print_tables(Database& db) {
  for (const std::string& name : db.catalog().table_names()) {
    const Table* table = db.catalog().get_table(name);
    std::cout << name << " " << table->schema().to_string() << ", "
              << table->num_rows() << " rows\n";
  }
}

void print_stats(Database& db) {
  const BufStats& stats = db.buffer_manager().get_buf_stats();
  std::cout << "accesses: " << stats.accesses << ", disk reads: " << stats.diskreads
            << ", disk writes: " << stats.diskwrites << "\n";
}

// Reads statements from `in` and runs them. Returns false if the user asked to quit.
bool run_statements(Database& db, std::istream& in, bool interactive) {
  std::string statement;
  std::string line;
  bool in_string = false;
  if (interactive) std::cout << "minirel> " << std::flush;
  while (std::getline(in, line)) {
    if (statement.empty() && !line.empty() && line[0] == '\\') {
      if (line == "\\q") return false;
      if (line == "\\d") {
        print_tables(db);
      } else if (line == "\\stats") {
        print_stats(db);
      } else {
        std::cout << "unknown command " << line << "\n";
      }
    } else {
      for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        // Skip comments, which start with -- and run to the end of the line.
        if (c == '-' && !in_string && i + 1 < line.size() && line[i + 1] == '-') {
          break;
        }
        statement += c;
        if (c == '\'') in_string = !in_string;
        if (c == ';' && !in_string) {
          QueryResult result;
          const Status status = db.execute(statement, result);
          if (status != Status::Ok) {
            std::cout << "Error (" << status << "): " << result.message << "\n";
          } else {
            std::cout << result.to_string();
          }
          statement.clear();
        }
      }
      if (statement.find_first_not_of(" \t\r") == std::string::npos) {
        statement.clear();
      } else {
        statement += '\n';
      }
    }
    if (interactive) {
      std::cout << (statement.empty() ? "minirel> " : "    ...> ") << std::flush;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  std::string policy = "lru";
  std::size_t num_frames = 64;
  std::string script;
  std::string tpch_directory;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg.rfind("--buffer-manager=", 0) == 0) {
      policy = arg.substr(17);
    } else if (arg.rfind("--frames=", 0) == 0) {
      num_frames = std::stoul(arg.substr(9));
    } else if (arg == "--tpch") {
      tpch_directory = QO_TPCH_DATA_DIR;
    } else if (arg.rfind("--tpch=", 0) == 0) {
      tpch_directory = arg.substr(7);
    } else if (arg == "-f" && i + 1 < argc) {
      script = argv[++i];
    } else {
      print_usage();
      return arg == "--help" ? 0 : 1;
    }
  }

  std::shared_ptr<BufferManager> buf_mgr;
  if (policy == "lru") {
    buf_mgr = std::make_shared<LRUBufferManager>(num_frames);
  } else if (policy == "clock") {
    buf_mgr = std::make_shared<ClockBufferManager>(num_frames);
  } else {
    print_usage();
    return 1;
  }
  Database db(buf_mgr);

  if (!tpch_directory.empty()) {
    QueryResult result;
    const Status status = load_tpch(db, tpch_directory, result);
    if (status != Status::Ok) {
      std::cerr << "cannot load the TPC-H tables (" << status << "): "
                << result.message << "\n";
      return 1;
    }
    std::cout << result.message;
  }
  if (!script.empty()) {
    std::ifstream file(script);
    if (!file) {
      std::cerr << "cannot open " << script << "\n";
      return 1;
    }
    if (!run_statements(db, file, /*interactive=*/false)) return 0;
  }
  const bool interactive = ::isatty(STDIN_FILENO) != 0;
  run_statements(db, std::cin, interactive);
  if (interactive) std::cout << "\n";
  return 0;
}
