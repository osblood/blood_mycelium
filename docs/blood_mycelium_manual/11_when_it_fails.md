# When It Fails

**`hmycelium status` says what is wrong, in words. Start there.** The log is at `hmycelium --logs`.

| It says | Do |
|---|---|
| no link is up yet | wait ten seconds. Then `hmycelium peers`: is each one `trying`? Then this machine cannot reach them: look at its network and firewall |
| nobody can link to this node: its port is taken | another program has that port: `hmycelium set port 0` |
| this program may not make the interface: only root may | root makes it for you: [The Interface](03_interface.md) |
| the interface is there, but it is off or does not have the address | root made it for another address: remove it, and make it again with the one of `status` |
| `400::/7` goes over … already | another node has it. Fine when you want that; else stop the other one |
| no answer came in time | is the other node on? `hmycelium owner ADDRESS` says whether the network knows it. A Rust node does not answer `ping`: use `ping6` |
| `settings.json`: … | the file was changed by hand and is wrong. The node does not start, so that nothing is thrown away: repair it |
| it does not answer | it is not running: `hmycelium --start` |

## Tests

| Command | Tests |
|---|---|
| `make test` | the rules, with nodes in memory |
| `make release test-pair` | nodes of root and you as real services: links, interface, errors, a third node, messages, a Rust node when one runs. Needs sudo, takes a minute |
| `make performance` | how fast it is, beside the Rust program: [Measured](08_measured.md) |

`test-pair` puts its interfaces in network namespaces of their own. A node that runs on the machine goes on, and so does its interface.
