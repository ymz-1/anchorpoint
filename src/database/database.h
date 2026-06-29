#pragma once

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

namespace anchor {

class AnchorDbImpl;
class AnchorDb {
 public:
  struct Data {
    int32_t id;
    int32_t priority;
    uint64_t timestamp;
    std::vector<char> content;
  };

 public:
  AnchorDb(std::string db_path);

  ~AnchorDb();

  void InsertData(const Data& data);

  void DeleteData(const Data& data);

  void DeleteDatas(const std::vector<Data>& datas);

  std::vector<Data> QueryData(int32_t limit);

 private:
  std::unique_ptr<AnchorDbImpl> impl_;
};

}  // namespace anchor
