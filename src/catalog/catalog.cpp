#include "catalog/catalog.h"

#include <iostream>
#include <system_error>
#include <utility>

namespace minirel {

Catalog::Catalog(std::shared_ptr<BufferManager> buf_mgr,
                 std::filesystem::path directory)
    : buf_mgr_(std::move(buf_mgr)), directory_(std::move(directory)) {
  std::filesystem::create_directories(directory_);
}

Catalog::~Catalog() {
  // The buffer manager may outlive the catalog, so if the catalog is destructed, 
  // it should not have any table pages in the buffer manager.
  for (const std::unique_ptr<Table>& table : tables_) {
    if (Status s = buf_mgr_->flush_file(table->file()); s != Status::Ok) {
      std::cerr << "Catalog: failed to flush table " << table->name() << ": "
                << s << '\n';
    }
  }
  tables_.clear();
  std::error_code ignored;
  std::filesystem::remove_all(directory_, ignored);
}

Status Catalog::create_table(const std::string& name, const Schema& schema,
                             Table*& table) {
  if (get_table(name) != nullptr) return Status::TableExists;

  const std::filesystem::path path = directory_ / (name + ".tbl");
  std::unique_ptr<Table> created;
  if (Status s = Table::create(path.string(), name, schema, created);
      s != Status::Ok) {
    return s;
  }
  table = created.get();
  tables_.push_back(std::move(created));
  return Status::Ok;
}

Table* Catalog::get_table(std::string_view name) const {
  for (const std::unique_ptr<Table>& table : tables_) {
    if (names_equal(table->name(), name)) return table.get();
  }
  return nullptr;
}

std::vector<std::string> Catalog::table_names() const {
  std::vector<std::string> names;
  names.reserve(tables_.size());
  for (const std::unique_ptr<Table>& table : tables_) names.push_back(table->name());
  return names;
}

}  // namespace minirel
