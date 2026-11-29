#include "storage/table.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace minirel {

namespace {

ColumnPageHeader decode_header(const Page& page) {
  ColumnPageHeader header;
  std::memcpy(&header, page.data.data(), sizeof header);
  return header;
}

void encode_header(const ColumnPageHeader& header, Page& page) {
  std::memcpy(page.data.data(), &header, sizeof header);
}

// Returns a pointer indicating where value number `index` is stored on `page`.
char* value_ptr(Page& page, std::size_t index, std::size_t value_size) {
  return page.data.data() + sizeof(ColumnPageHeader) + index * value_size;
}

const char* value_ptr(const Page& page, std::size_t index, std::size_t value_size) {
  return page.data.data() + sizeof(ColumnPageHeader) + index * value_size;
}

// Copies values [begin, begin + count) of `values` onto `page`, starting at value number `index`.
void encode_values(const ColumnVector& values, std::size_t begin,
                   std::size_t count, Page& page, std::size_t index,
                   std::size_t value_size) {
  switch (values.type()) {
    case TypeId::Integer:
      std::memcpy(value_ptr(page, index, value_size), values.ints().data() + begin,
                  count * value_size);
      break;
    case TypeId::Double:
      std::memcpy(value_ptr(page, index, value_size),
                  values.doubles().data() + begin, count * value_size);
      break;
    case TypeId::Varchar:
      for (std::size_t i = 0; i < count; ++i) {
        const std::string& text = values.strings()[begin + i];
        char* dest = value_ptr(page, index + i, value_size);
        std::memset(dest, 0, value_size);
        std::memcpy(dest, text.data(), text.size());
      }
      break;
  }
}

// Appends `count` values of `page`, starting at value number `index`, to `out`.
void decode_values(const Page& page, std::size_t index, std::size_t count,
                   std::size_t value_size, ColumnVector& out) {
  switch (out.type()) {
    case TypeId::Integer: {
      ColumnVector::Ints& ints = out.ints();
      const std::size_t old_size = ints.size();
      ints.resize(old_size + count);
      std::memcpy(ints.data() + old_size, value_ptr(page, index, value_size),
                  count * value_size);
      break;
    }
    case TypeId::Double: {
      ColumnVector::Doubles& doubles = out.doubles();
      const std::size_t old_size = doubles.size();
      doubles.resize(old_size + count);
      std::memcpy(doubles.data() + old_size, value_ptr(page, index, value_size),
                  count * value_size);
      break;
    }
    case TypeId::Varchar:
      for (std::size_t i = 0; i < count; ++i) {
        const char* src = value_ptr(page, index + i, value_size);
        // Strings shorter than the column's length are padded with zeros.
        out.strings().emplace_back(src, ::strnlen(src, value_size));
      }
      break;
  }
}

}  // namespace

// ===== Table =====

Status Table::create(const std::string& path, std::string name, Schema schema,
                     std::unique_ptr<Table>& table) {
  if (schema.num_columns() == 0) return Status::InvalidArgument;
  for (const Column& column : schema.columns()) {
    if (column.type == TypeId::Varchar &&
        (column.length == 0 || column.length > MAX_VARCHAR_LENGTH)) {
      return Status::InvalidArgument;
    }
  }

  if (Status s = File::create(path, static_cast<int>(schema.num_columns()));
      s != Status::Ok) {
    return s;
  }
  table.reset(new Table(std::move(name), std::move(schema), File(path)));
  return Status::Ok;
}

std::size_t Table::value_size(std::size_t column) const {
  const Column& col = schema_.column(column);
  switch (col.type) {
    case TypeId::Integer: return sizeof(std::int64_t);
    case TypeId::Double:  return sizeof(double);
    case TypeId::Varchar: return col.length;
  }
  return 0;
}

std::size_t Table::values_per_page(std::size_t column) const {
  return (MINIREL_PAGE_SIZE - sizeof(ColumnPageHeader)) / value_size(column);
}

Status Table::append(BufferManager& buf_mgr, const Batch& rows) {
  if (!rows.matches(schema_)) return Status::InvalidArgument;
  for (std::size_t column = 0; column < schema_.num_columns(); ++column) {
    if (schema_.column(column).type != TypeId::Varchar) continue;
    for (const std::string& text : rows.column(column).strings()) {
      if (text.size() > schema_.column(column).length) {
        return Status::InvalidArgument;
      }
    }
  }

  for (std::size_t column = 0; column < schema_.num_columns(); ++column) {
    if (Status s = append_column(buf_mgr, column, rows.column(column));
        s != Status::Ok) {
      return s;
    }
  }
  num_rows_ += rows.num_rows();
  return Status::Ok;
}

Status Table::append_row(BufferManager& buf_mgr, const Row& row) {
  if (row.size() != schema_.num_columns()) return Status::InvalidArgument;
  for (std::size_t column = 0; column < row.size(); ++column) {
    if (row[column].type() != schema_.column(column).type) {
      return Status::InvalidArgument;
    }
  }
  Batch batch(schema_);
  batch.append_row(row);
  return append(buf_mgr, batch);
}

Status Table::append_column(BufferManager& buf_mgr, std::size_t column,
                            const ColumnVector& values) {
  const int column_no = static_cast<int>(column);
  const std::size_t size = value_size(column);
  const std::size_t capacity = values_per_page(column);

  int last_page_no;
  if (Status s = file_.get_last_page(column_no, last_page_no); s != Status::Ok) {
    return s;
  }
  
  std::size_t used = num_rows_ == 0 ? capacity : (num_rows_ - 1) % capacity + 1;

  std::size_t written = 0;
  while (written < values.size()) {
    int page_no = last_page_no;
    Page* page = nullptr;
    const bool is_new_page = (used == capacity);
    if (is_new_page) {
      if (Status s = buf_mgr.alloc_page(&file_, page_no, page); s != Status::Ok) {
        return s;
      }
      used = 0;
    } else {
      if (Status s = buf_mgr.read_page(&file_, page_no, page); s != Status::Ok) {
        return s;
      }
    }

    const std::size_t count = std::min(capacity - used, values.size() - written);
    encode_values(values, written, count, *page, used, size);
    used += count;
    written += count;
    encode_header({INVALID_PAGE_NO, static_cast<int>(used)}, *page);
    if (Status s = buf_mgr.unpin_page(&file_, page_no, /*dirty=*/true);
        s != Status::Ok) {
      return s;
    }

    if (is_new_page) {
      // Link the new page to the end of the column's chain of pages.
      if (last_page_no != INVALID_PAGE_NO) {
        Page* last_page = nullptr;
        if (Status s = buf_mgr.read_page(&file_, last_page_no, last_page);
            s != Status::Ok) {
          return s;
        }
        ColumnPageHeader header = decode_header(*last_page);
        header.next_page = page_no;
        encode_header(header, *last_page);
        if (Status s = buf_mgr.unpin_page(&file_, last_page_no, /*dirty=*/true);
            s != Status::Ok) {
          return s;
        }
      }
      if (Status s = file_.append_page(column_no, page_no); s != Status::Ok) {
        return s;
      }
      last_page_no = page_no;
    }
  }
  return Status::Ok;
}

ColumnPageHeader Table::read_page_header(const Page& page) {
  return decode_header(page);
}

Status Table::read_page_values(std::size_t column, const Page& page,
                               std::size_t first, std::size_t count,
                               ColumnVector& out) const {
  if (column >= schema_.num_columns() || out.type() != schema_.column(column).type) {
    return Status::InvalidArgument;
  }
  const ColumnPageHeader header = decode_header(page);
  if (header.num_values < 0 ||
      first + count > static_cast<std::size_t>(header.num_values)) {
    return Status::InvalidArgument;
  }
  decode_values(page, first, count, value_size(column), out);
  return Status::Ok;
}

}  // namespace minirel
