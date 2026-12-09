#!/usr/bin/env node
// 独立校验 tron-vanity 输出文件：私钥 -> TRON 地址（不依赖本工具的任何代码）
// 用法: node verify.mjs found.txt [模式] [N]
//   node verify.mjs found.txt lianhao 6
//   node verify.mjs found.txt shunzi 6
//   node verify.mjs found.txt match
import fs from 'node:fs';
import { getPublicKey } from '@noble/secp256k1';
import { keccak_256 } from '@noble/hashes/sha3.js';
import { sha256 } from '@noble/hashes/sha2.js';
const ALPHABET='123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz';
const N256 = 0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141n;
function h2b(h){ const o=new Uint8Array(32); for(let i=0;i<32;i++)o[i]=parseInt(h.slice(i*2,i*2+2),16); return o; }
function concat(...a){ const n=a.reduce((x,y)=>x+y.length,0),o=new Uint8Array(n); let p=0; for(const b of a){o.set(b,p);p+=b.length;} return o; }
function b58(b){ let z=0; while(z<b.length&&b[z]===0)z++; let num=0n; for(const x of b) num=(num<<8n)|BigInt(x); let s=''; while(num>0n){ s=ALPHABET[Number(num%58n)]+s; num/=58n; } return '1'.repeat(z)+s; }
function addressOf(keyHex){
  if (/[^0-9a-fA-F]/.test(keyHex) || keyHex.length!==64) throw new Error('bad key');
  if (BigInt('0x'+keyHex) >= N256) throw new Error('key out of range');
  const pub=getPublicKey(h2b(keyHex), false);
  const kh=keccak_256(pub.subarray(1));
  const body=concat(Uint8Array.from([0x41]), kh.subarray(12));
  const chk=sha256(sha256(body)).subarray(0,4);
  return b58(concat(body,chk));
}
const idx=(c)=>ALPHABET.indexOf(c);
const file=process.argv[2];
if(!file){ console.log('用法: node verify.mjs <found.txt> [lianhao N | shunzi N | match]'); process.exit(2); }
const mode=process.argv[3]||'';
const N=parseInt(process.argv[4]||'0');
const lines=fs.readFileSync(file,'utf8').split(/\r?\n/).filter(l=>/Key:/.test(l));
let ok=0,bad=0,pat=0;
for(const line of lines){
  const m=line.match(/Key:\s*([0-9a-fA-F]{64})\s+Address:\s*(T[1-9A-HJ-NP-Za-km-z]{33})/);
  if(!m){ bad++; console.log('无法解析行:', line); continue; }
  const calc=addressOf(m[1]);
  if(calc===m[2]) ok++; else { bad++; console.log('校验失败! 文件地址:',m[2],'计算地址:',calc); }
  const a=m[2]; let good=true;
  if(mode==='lianhao' && N>0){ const c=a[33]; good=false; let n=1; for(let i=32;i>=0&&n<N;i--){ if(a[i]===c)n++; else break; } good=n>=N; }
  else if(mode==='shunzi' && N>0){ let last=idx(a[33]); good=last>=N-1; if(good) for(let i=1;i<N;i++){ if(idx(a[33-i])!==last-i){ good=false; break; } } }
  if(!good){ pat++; console.log('模式不匹配:', a); }
}
console.log('检查 '+lines.length+' 条：私钥->地址一致 '+ok+' 条，失败 '+bad+' 条，模式不符 '+pat+' 条');
process.exit((bad||pat)?1:0);
