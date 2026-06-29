#include "database/database.h"

#include "third_party/sqlite/sqlite_orm.h"

using namespace sqlite_orm;
namespace anchor {

inline auto InitStorage(const std::string& path) {
  return make_storage(
      path, make_table("anchor_data",
                       make_column("id", &AnchorDb::Data::id,
                                   primary_key().autoincrement()),
                       make_column("priority", &AnchorDb::Data::priority),
                       make_column("timestamp", &AnchorDb::Data::timestamp),
                       make_column("content", &AnchorDb::Data::content)));
}

class AnchorDbImpl {
 public:
  using DBStorage = decltype(InitStorage(""));

 public:
  AnchorDbImpl(std::string db_path) : db_path_(db_path) {
    storage_ = std::make_unique<DBStorage>(InitStorage(db_path_));
    storage_->sync_schema();
  }

  ~AnchorDbImpl() {}

  void InsertData(const AnchorDb::Data& data) {
    auto guard = storage_->transaction_guard();
    storage_->insert(data);
    guard.commit();
  }

  void DeleteData(const AnchorDb::Data& data) {
    auto guard = storage_->transaction_guard();
    storage_->remove_all<AnchorDb::Data>(
        where(c(&AnchorDb::Data::id) == data.id));
    guard.commit();
  }

  void DeleteDatas(const std::vector<AnchorDb::Data>& datas) {
    auto guard = storage_->transaction_guard();
    for (const auto& data : datas) {
      storage_->remove_all<AnchorDb::Data>(
          where(c(&AnchorDb::Data::id) == data.id));
    }
    guard.commit();
  }

  std::vector<AnchorDb::Data> QueryData(int32_t limit_size) {
    auto limited = storage_->get_all<AnchorDb::Data>(
        order_by(&AnchorDb::Data::priority).desc(), limit(limit_size));
    return limited;
  }

 private:
  std::string db_path_;

  std::unique_ptr<DBStorage> storage_;
};

AnchorDb::AnchorDb(std::string db_path)
    : impl_{std::make_unique<AnchorDbImpl>(std::move(db_path))} {}

AnchorDb::~AnchorDb() {}

void AnchorDb::InsertData(const Data& data) { impl_->InsertData(data); }

void AnchorDb::DeleteData(const Data& data) { impl_->DeleteData(data); }

void AnchorDb::DeleteDatas(const std::vector<Data>& datas) {
  impl_->DeleteDatas(datas);
}

std::vector<AnchorDb::Data> AnchorDb::QueryData(int32_t limit) {
  return impl_->QueryData(limit);
}

}  // namespace anchor
