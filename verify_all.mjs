#!/usr/bin/env node
// 校验 tron-vanity 生成的分类结果文件（私钥->地址 + 分类是否与文件名一致）
// 用法: node verify_all.mjs [目录]   默认当前目录
import fs from 'node:fs';
import path from 'node:path';
import { getPublicKey } from '@noble/secp256k1';
import { keccak_256 } from '@noble/hashes/sha3.js';
import { sha256 } from '@noble/hashes/sha2.js';
const ALPHABET='123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz';
function h2b(h){ const o=new Uint8Array(32); for(let i=0;i<32;i++)o[i]=parseInt(h.slice(i*2,i*2+2),16); return o; }
function concat(...a){ const n=a.reduce((x,y)=>x+y.length,0),o=new Uint8Array(n); let p=0; for(const b of a){o.set(b,p);p+=b.length;} return o; }
function b58(b){ let z=0; while(z<b.length&&b[z]===0)z++; let num=0n; for(const x of b) num=(num<<8n)|BigInt(x); let s=''; while(num>0n){ s=ALPHABET[Number(num%58n)]+s; num/=58n; } return '1'.repeat(z)+s; }
function addressOf(k){ const pub=getPublicKey(h2b(k),false); const kh=keccak_256(pub.subarray(1)); const raw=concat(Uint8Array.from([0x41]),kh.subarray(12)); return b58(concat(raw,sha256(sha256(raw)).subarray(0,4))); }
const idx=(c)=>ALPHABET.indexOf(c);
function trailSame(a){ const c=a[33]; let n=1; for(let i=32;i>=0&&n<33;i--){ if(a[i]===c)n++; else break; } return n; }
function fold(c){ return c>='A'&&c<='Z' ? c.toLowerCase() : c; }
function trailSameCI(a){ const c=fold(a[33]); let n=1; for(let i=32;i>=0&&n<33;i--){ if(fold(a[i])===c)n++; else break; } return n; }
function trailSeq(a){ const last=idx(a[33]); if(last<0) return 1; let n=1; for(let i=1;i<34;i++){ if(idx(a[33-i])===last-i) n++; else break; } return n; }

const dir = process.argv[2] || '.';
const files = fs.readdirSync(dir);
let total=0, ok=0, bad=0, patBad=0;
for (const name of files) {
  let mode=null, N=0, cls=null;
  let m;
  if ((m = /^(\d+)A(不区分大小写字母|数字|字母)地址\.txt$/.exec(name))) {
    N=parseInt(m[1]); cls=m[2];
    mode = cls==='不区分大小写字母' ? 'lianhao_ci' : 'lianhao';
  }
  else if ((m = /^(\d+)位顺子地址\.txt$/.exec(name))) { mode='shunzi'; N=parseInt(m[1]); }
  else if (name === '高仿地址.txt' || name === '自定义地址.txt') { mode='match'; }
  else continue;
  const lines = fs.readFileSync(path.join(dir,name),'utf8').split(/\r?\n/).filter(l=>l.trim());
  let fok=0, fbad=0, fpat=0;
  for (const line of lines) {
    const mm = line.match(/Key:\s*([0-9a-fA-F]{64})\s+Address:\s*(T[1-9A-HJ-NP-Za-km-z]{33})/);
    if (!mm) { fbad++; continue; }
    total++;
    let calc; try { calc = addressOf(mm[1]); } catch(e) { fbad++; continue; }
    if (calc !== mm[2]) { fbad++; console.log('  [X] 私钥/地址不匹配:', name, mm[2]); continue; }
    fok++; ok++;
    const a=mm[2];
    if (mode==='lianhao') {
      const n=trailSame(a); const c=a[33]; const isNum = c>='0'&&c<='9';
      const wantCls = isNum ? '数字' : '字母';
      if (n!==N || wantCls!==cls) { fpat++; patBad++; console.log('  [X] 分类不符:', name, a, '实际'+n+'A', wantCls); }
    } else if (mode==='lianhao_ci') {
      const n=trailSameCI(a); const c=a[33]; const isNum = c>='0'&&c<='9';
      const run=a.slice(34-n);
      const mixed=/[A-Z]/.test(run)&&/[a-z]/.test(run);
      if (isNum || n!==N || !mixed) { fpat++; patBad++; console.log('  [X] 忽略大小写分类不符:', name, a, '实际'+n+'A', mixed?'混合':'非混合'); }
    } else if (mode==='shunzi') {
      if (trailSeq(a) < N) { fpat++; patBad++; console.log('  [X] 顺子不符:', name, a); }
    }
  }
  if (lines.length) console.log(' ' + (fbad||fpat?'FAIL':'OK  ') + '  ' + name + ' 条数=' + lines.length + (fbad?' 私钥错='+fbad:'') + (fpat?' 分类错='+fpat:''));
  bad += fbad;
}
console.log('\n总计 ' + total + ' 条: 私钥->地址一致 ' + ok + ' 条, 不匹配 ' + bad + ' 条, 分类不符 ' + patBad + ' 条');
process.exit((bad||patBad)?1:0);
