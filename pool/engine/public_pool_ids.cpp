// CATH native mempool read-only public projection.
// Uses the same LMDB version and txpool metadata struct as the node.
// No private tx blobs, addresses or keys are read. Only eligible public hashes.
#include "blockchain_db/blockchain_db.h"
#include <lmdb.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>
#include <string>
#include <algorithm>
#include <cstddef>
#include <cstdint>

using cryptonote::txpool_tx_meta_t;
static_assert(sizeof(txpool_tx_meta_t)==192,"unexpected CATH metadata ABI");
static_assert(offsetof(txpool_tx_meta_t,kept_by_block)==112,"unexpected relay layout");
static_assert(offsetof(txpool_tx_meta_t,padding)==116,"unexpected relay bitfields");
static constexpr uint64_t max_age=36*60*60;
static bool eligible(const txpool_tx_meta_t& m,uint64_t now) {
  // Native relay_category::broadcasted is block/fluff. Deliberately use
  // only fluff, excluding alt-block transactions, stem/forward/local/none,
  // pruned, conflicting, zero-fee and expired transactions.
  return m.kept_by_block==0 && m.do_not_relay==0 && m.is_local==0
    && m.dandelionpp_stem==0 && m.is_forwarding==0 && !m.pruned
    && !m.double_spend_seen && m.bf_padding==0 && m.relayed==1
    && m.weight>0 && m.weight<=1000000 && m.fee>0
    && m.receive_time>0 && m.receive_time<=now && now-m.receive_time<=max_age
    && m.last_relayed_time>=m.receive_time && m.last_relayed_time<=now;
}
static bool self_test() {
  txpool_tx_meta_t m{};
  m.relayed=1;m.weight=1;m.fee=1;m.receive_time=100;m.last_relayed_time=100;
  if(!eligible(m,101))return false;
  auto bad=m;bad.kept_by_block=1;if(eligible(bad,101))return false;
  bad=m;bad.do_not_relay=1;if(eligible(bad,101))return false;
  bad=m;bad.is_local=1;if(eligible(bad,101))return false;
  bad=m;bad.dandelionpp_stem=1;if(eligible(bad,101))return false;
  bad=m;bad.is_forwarding=1;if(eligible(bad,101))return false;
  bad=m;bad.pruned=1;if(eligible(bad,101))return false;
  bad=m;bad.double_spend_seen=1;if(eligible(bad,101))return false;
  bad=m;bad.relayed=0;if(eligible(bad,101))return false;
  bad=m;bad.last_relayed_time=UINT64_MAX;if(eligible(bad,101))return false;
  bad=m;bad.fee=0;if(eligible(bad,101))return false;
  if(eligible(m,100+max_age+1))return false;
  if(eligible(m,99))return false;
  return true;
}
struct row {std::string hash;uint64_t received,weight,fee;};
int main(int argc,char** argv) {
  if(argc==2 && std::strcmp(argv[1],"--self-test")==0) {
    if(!self_test())return 2;
    std::puts("public relay metadata filter: PASS");return 0;
  }
  if(argc!=2||argv[1][0]!='/'||!self_test())return 2;
  MDB_env* env=nullptr; MDB_txn* txn=nullptr; MDB_cursor* cur=nullptr;
  MDB_dbi db=0; MDB_val k{},v{};
  int rc=mdb_env_create(&env);
  if(!rc)rc=mdb_env_set_maxdbs(env,128);
  if(!rc)rc=mdb_env_open(env,argv[1],MDB_RDONLY,0);
  if(!rc)rc=mdb_txn_begin(env,nullptr,MDB_RDONLY,&txn);
  if(!rc)rc=mdb_dbi_open(txn,"txpool_meta",0,&db);
  if(!rc)rc=mdb_cursor_open(txn,db,&cur);
  std::vector<row> rows;
  size_t scanned=0;
  const auto now=static_cast<uint64_t>(std::time(nullptr));
  if(!rc) {
    for(rc=mdb_cursor_get(cur,&k,&v,MDB_FIRST);rc==0;rc=mdb_cursor_get(cur,&k,&v,MDB_NEXT)) {
      if(++scanned>20000||k.mv_size!=32||v.mv_size!=sizeof(txpool_tx_meta_t)){rc=MDB_CORRUPTED;break;}
      txpool_tx_meta_t m{};
      std::memcpy(&m,v.mv_data,sizeof(m));
      if(!eligible(m,now))continue;
      std::string hex;hex.reserve(64);
      const auto* data=static_cast<const unsigned char*>(k.mv_data);
      for(size_t i=0;i<32;++i){hex.push_back("0123456789abcdef"[data[i]>>4]);hex.push_back("0123456789abcdef"[data[i]&15]);}
      rows.push_back({hex,m.receive_time,m.weight,m.fee});
    }
    if(rc==MDB_NOTFOUND)rc=0;
  }
  if(cur)mdb_cursor_close(cur);
  if(txn)mdb_txn_abort(txn);
  if(env)mdb_env_close(env);
  if(rc){std::fprintf(stderr,"CATH mempool snapshot failed: %s\n",mdb_strerror(rc));return 1;}
  std::sort(rows.begin(),rows.end(),[](const row&a,const row&b){return a.received<b.received||(a.received==b.received&&a.hash<b.hash);});
  for(const auto& r:rows)std::printf("%s %llu %llu %llu\n",r.hash.c_str(),(unsigned long long)r.received,(unsigned long long)r.weight,(unsigned long long)r.fee);
  return 0;
}
