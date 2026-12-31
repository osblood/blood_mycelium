# Methods

**Other programs manage the node and send messages through these methods**, over `hero_router` as with every Hero service: service `blood_mycelium`, domain `network`. `status_get` is public; all other methods require a capability grant (`mycelium.look`, `mycelium.settings`, or `mycelium.messages`).

```bash
curl -s --unix-socket ~/hero/var/sockets/local/hero_router/rpc.sock \
  http://x/local/blood_mycelium/api/network/rpc \
  -d '{"jsonrpc":"2.0","id":1,"method":"status_get","params":{}}'
```

For visual type and RPC flow diagrams generated directly from `services/blood_mycelium/oschemas/network/network.oschema`, see the **OSchema Diagrams** chapter that follows.

!!oschema_api path:../../services/blood_mycelium/oschemas name:'Methods in detail'
