#pragma once

#include <string>

#include "common/status.h"
#include "database/database.h"

namespace minirel {

/**
 * @brief Loads the modified TPC-H data set in the `tpch-data` directory of
 * this repository into a database. The schemas of the tables of our TPC-H 
 * dataset are in `tpch-data/schema.sql`. This function is useful for
 * testing your executors on a larger dataset, and for benchmarking.
 *
 * This function propagates any errors returned by Database::execute and
 * Database::import_file. If it fails, `result.message` describes the
 * problem. It returns Ok on success.
 *
 * @param db Database to load the tables into
 * @param directory Path of the tpch-data directory
 * @param result Result whose message reports what was loaded
 * @return Status
 */
[[nodiscard]] Status load_tpch(Database& db, const std::string& directory,
                               QueryResult& result);

}  // namespace minirel
