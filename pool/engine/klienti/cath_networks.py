"""Release identities shared by CATH pool and round synchronization."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Network:
    name: str
    wire_name: str
    node_nettype: str
    genesis: str
    staking_height: int | None = None
    rules_version: int | None = None

    def matches_node(self, info):
        return (info.get("nettype") == self.node_nettype and
                (self.staking_height is None or info.get("cath_staking_activation_height") == self.staking_height) and
                (self.rules_version is None or info.get("cath_rules_version") == self.rules_version))


NETWORKS = {row.name: row for row in (
    Network("regtest", "cath-native-htp-regtest", "fakechain",
            "3f42c133414abedd77c2dbe1851b9e8415b64464b05ee0294d72e858f33622a4"),
    Network("rehearsal", "cath-htp-rehearsal", "mainnet",
            "ebb630104c61b8b0c80302d9f2ce6721819d89ec5e46608e3d62b3fd03cd8cc5"),
    Network("rehearsal-10000", "cath-htp-rehearsal-10000", "mainnet",
            "a657b1076ae155f1594fe908dba333b04a21f4b57fbbc932842a2cf9acee61b5", 10000, 1),
    Network("mainnet", "cath-htp-mainnet", "mainnet",
            "699935a24cc576ea28fce38dfe5bd2ad3dc3ca6454d75be6d0dacb7d55326ddb", 10000, 1),
)}
