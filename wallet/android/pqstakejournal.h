#pragma once
#include "pqstakewire.h"
#include <QString>
#include <optional>
namespace cath_pq_stake_wallet {
struct Record {Review review;Signed tx;};
class Journal {
public:
    Journal(QString path,QString address,QString owner);
    bool exists() const;
    std::optional<Record> load() const;
    bool persist(const Record &r) const;
    bool archive(const Record &r) const;
private:
    QString directory,address,owner;
};
}
