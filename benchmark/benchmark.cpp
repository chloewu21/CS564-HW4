#include <chrono>
#include <iostream>
#include <memory>
#include <string>

#include "database/database.h"
#include "database/tpch.h"
#include "storage/clock_buffer_manager.h"
#include "storage/lru_buffer_manager.h"

using namespace minirel;

// Benchmarks run on the modified TPC-H data set in the tpch-data directory
// of the repository (see the writeup for a description of its tables).
// QO_TPCH_DATA_DIR is the path of that directory. It is set by CMake.
const std::string kTpchDirectory = QO_TPCH_DATA_DIR;

// Basic benchmark where we load the TPC-H tables and run a query with a
// filter and an aggregation on the lineitem table. This function returns
// the runtime of this benchmark in milliseconds, and prints the result 
// and the buffer manager statistics of the query.
double basic_workload(const std::shared_ptr<BufferManager>& buf_mgr) {
  Database db(buf_mgr);
  QueryResult result;
  if (load_tpch(db, kTpchDirectory, result) != Status::Ok) {
    std::cerr << "cannot load the TPC-H tables: " << result.message << "\n";
    return -1;
  }

  // We flush the table files first to ensure that the query execution time is measured
  // accurately, without any interference from previously cached data in the buffer pool.
  if (buf_mgr->flush_file(db.catalog().get_table("lineitem")->file()) != Status::Ok) {
    return -1;
  }
  buf_mgr->clear_buf_stats();
  auto start = std::chrono::steady_clock::now();

  const std::string query =
      "SELECT SUM(l_extendedprice * l_discount), COUNT(*) FROM lineitem "
      "WHERE l_shipdate >= '1994-01-01' AND l_shipdate < '1995-01-01' "
      "AND l_discount BETWEEN 0.05 AND 0.07 AND l_quantity < 24";
  if (db.execute(query, result) != Status::Ok) {
    std::cerr << "query failed: " << result.message << "\n";
    return -1;
  }

  auto end = std::chrono::steady_clock::now();
  double elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();

  // We print the result of the query and the buffer manager statistics.
  std::cout << result.to_string();
  const BufStats& stats = buf_mgr->get_buf_stats();
  std::cout << "  accesses: " << stats.accesses
            << ", disk reads: " << stats.diskreads
            << ", disk writes: " << stats.diskwrites << "\n";
  return elapsed_ms;
}

double varied_input_size_benchmark(const std::string& end_date) {
  auto buf_mgr = std::make_shared<LRUBufferManager>(1000);
  Database db(buf_mgr);
  QueryResult result;
  if (load_tpch(db, kTpchDirectory, result) != Status::Ok) {
    std::cerr << "cannot load the TPC-H tables: " << result.message << "\n";
    return -1;
  }

  // Flush table files to remove previously cached data in buffer pool
  if (buf_mgr->flush_file(db.catalog().get_table("lineitem")->file()) != Status::Ok) {
    return -1;
  }
  buf_mgr->clear_buf_stats();
  auto start = std::chrono::steady_clock::now();

  const std::string query =
      "SELECT SUM(l_quantity), COUNT(*) FROM lineitem "
      "WHERE l_shipdate >= '1994-01-01' AND l_shipdate < '" + end_date + "'";

  if (db.execute(query, result) != Status::Ok) {
    std::cerr << "query failed: " << result.message << "\n";
    return -1;
  }

  auto end = std::chrono::steady_clock::now();
  double elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();

  // Print query results and buffer manager stats
  std::cout << result.to_string();
  const BufStats& stats = buf_mgr->get_buf_stats();
  std::cout << "  accesses: " << stats.accesses
            << ", disk reads: " << stats.diskreads
            << ", disk writes: " << stats.diskwrites << "\n";
  return elapsed_ms;

}

int main() {
  // // Running workload on LRU buffer manager instance.
  // std::cout << "LRU Buffer Manager:\n";
  // double lru_ms = basic_workload(std::make_shared<LRUBufferManager>(1000));
  // std::cout << "  time: " << lru_ms << " ms\n";

  // // Running workload on Clock buffer manager instance.
  // std::cout << "Clock Buffer Manager:\n";
  // double clock_ms = basic_workload(std::make_shared<ClockBufferManager>(1000));
  // std::cout << "  time: " << clock_ms << " ms\n";

  const std::string end_dates[] = {"1994-07-01", "1995-01-01", "1995-07-01"};
  for (auto& end_date : end_dates) {
    std::cout << "End date: " << end_date << "\n";
    const double time = varied_input_size_benchmark(end_date);
    std::cout << " time: " << time << "ms\n";
  }
  return 0;
}
