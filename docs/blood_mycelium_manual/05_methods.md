# Methods

**Other programs manage the node and send messages through these methods**, over hero_router as with every Hero service: service `blood_mycelium`, domain `network`. `status_get` is for everybody; all others need an administrator.

```bash
curl -s --unix-socket ~/hero/var/sockets/local/hero_router/rpc.sock \
  http://x/local/blood_mycelium/api/network/rpc \
  -d '{"jsonrpc":"2.0","id":1,"method":"status_get","params":{}}'
```

!!oschema_api path:../../services/blood_mycelium/oschemas name:'Methods in detail'
