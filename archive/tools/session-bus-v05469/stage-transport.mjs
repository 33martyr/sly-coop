// Create an isolated project-owned transport extension; never modify project originals.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath} from 'node:url';
const here=path.dirname(fileURLToPath(import.meta.url)),root=path.resolve(here,'../..');
const out=process.argv[2]&&path.resolve(process.argv[2]);
if(!out||fs.existsSync(out))throw Error('Usage: node stage-transport.mjs NEW_EMPTY_STAGE_PATH');
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
function source(rel,expected){
 const b=fs.readFileSync(path.join(root,rel));
 if(hash(b)!==expected)throw Error('Source hash mismatch: '+rel);
 return b.toString('utf8').replace(/\r\n/g,'\n');
}
function once(s,from,to){
 if(s.split(from).length!==2)throw Error('Expected exactly one pinned insertion anchor');
 return s.replace(from,to);
}
let h=source('include/net_transport.hpp','aa5ed2e3e8422744af28acc4ad0761b80815d26787350cb5a22a37bb1287493f');
let cpp=source('src/net_transport.cpp','4c5b906e3fb6e21dc848dbcb76af7144e90da09bbf85dc70482821c96097321b');
h=once(h,'    void stop();','    void disconnect(std::uint8_t id, bool drain = false);\n    void stop();');
cpp=once(cpp,'        bool ok = (peer.slot || Clock::now() - peer.since <= handshake_limit);',
 '        bool ok = (peer.slot || Clock::now() - peer.since <= handshake_limit) &&\n                  (!peer.closing || Clock::now() - peer.since <= handshake_limit);');
cpp=once(cpp,'bool Host::broadcast(std::span<const std::uint8_t> b) {',
 'void Host::disconnect(std::uint8_t id, bool drain) {\n'
 +'    if (!id || id >= max_players) return;\n'
 +'    for (auto it=p_->peers.begin(); it!=p_->peers.end(); ++it) if (it->slot==id) {\n'
 +'        if (drain && it->pending()) { it->closing=true; it->since=Clock::now(); }\n'
 +'        else p_->peers.erase(it);\n'
 +'        return;\n'
 +'    }\n}\n'
 +'bool Host::broadcast(std::span<const std::uint8_t> b) {');
fs.mkdirSync(out,{recursive:true});
fs.writeFileSync(path.join(out,'net_transport.hpp'),h);
fs.writeFileSync(path.join(out,'net_transport.cpp'),cpp);
console.log('Created isolated transport extension:',hash(Buffer.from(h)),hash(Buffer.from(cpp)));
