#!/usr/bin/env node
// Corpus test comparing bloodmix vs Repomix 1.19.0 across ALL 27 detection rules
// + @secretlint/secretlint-rule-filter-comments in @secretlint/secretlint-rule-preset-recommend.
// Every sample secret is constructed dynamically at runtime from benign fragments so no static
// secret tokens exist in the repository. Never prints matched secret strings.

import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

const BENCH_DIR = process.env.BENCH_DIR || path.join(os.homedir(), '.cache', 'bloodmix-bench');
const REPOMIX_BIN = process.env.REPOMIX_BIN || path.join(BENCH_DIR, 'npm', 'node_modules', '.bin', 'repomix');
const BLOODMIX_BIN = process.env.BLOODMIX_BIN || path.resolve(import.meta.dirname, '..', 'bloodmix');
const BASE_DIR = process.env.CORPUS_WORK_DIR || path.resolve(import.meta.dirname, '..', '..');

const rep = (s, n) => s.repeat(n);
const j = (...parts) => parts.join('');

// Build a synthetic 1Password service account token (valid base64 JSON object starting with ey...fQ)
function make1PasswordToken() {
  const payload = JSON.stringify({
    email: 'synthetic-test-user@example.invalid',
    account: 'A'.repeat(40),
    note: 'made-up-corpus-sample-not-real-1234567890',
  });
  const b64 = Buffer.from(payload, 'utf8').toString('base64');
  return j('ops', '_', b64);
}

// Build a synthetic PEM private key (valid base64 >= 100 chars starting with MI)
function makePemKey(kind = 'RSA ') {
  const hdr = j('-----BEGIN ', kind, 'PRIVATE KEY-----');
  const ftr = j('-----END ', kind, 'PRIVATE KEY-----');
  const body = j('MI', rep('ABCD1234efgh5678', 7));
  return `${hdr}\n${body}\n${ftr}\n`;
}

// Build a synthetic GCP service account JSON (long key so both privatekey and gcp fire in Repomix too)
function makeGcpJson(longKey) {
  return JSON.stringify({
    type: 'service_account',
    project_id: 'synthetic-project',
    private_key_id: '0123456789abcdef0123456789abcdef01234567',
    private_key: longKey ? makePemKey('') : j('-----BEGIN ', 'PRIVATE KEY-----\nshort\n-----END ', 'PRIVATE KEY-----\n'),
  }, null, 2);
}

// Each entry tests one rule with at least one positive (must flag) and one negative (must NOT flag).
const CASES = [
  {
    rule: 'aws',
    file: 'aws.env',
    pos: j('AWS_SECRET_ACCESS_KEY=', rep('Ab12Cd34', 5)),
    neg: j('AWS_SECRET_ACCESS_KEY=', 'wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY'),
  },
  {
    rule: 'gcp (json)',
    file: 'service-account.json',
    pos: makeGcpJson(true),
    neg: JSON.stringify({ project_id: 'demo', private_key_id: '1234', private_key: 'not-a-pem-key' }),
  },
  {
    rule: 'npm (access token)',
    file: 'npm_tok.txt',
    pos: j('token=', 'npm', '_', rep('Ab12Cd34e', 4)),
    neg: j('token=x', 'npm', '_', rep('Ab12Cd34e', 4)),
  },
  {
    rule: 'npm (.npmrc)',
    file: '.npmrc',
    pos: j('//registry.npmjs.org/:', '_authToken', '=fake_token_value_12345'),
    neg: j('//registry.npmjs.org/:', '_authToken', '=${NPM_TOKEN}'),
  },
  {
    rule: 'npm (package.json oauth)',
    file: 'package.json',
    pos: j('{"dep":"https://', 'fakeuser12345', ':x-oauth-basic@', 'github.com/org/repo.git"}'),
    neg: '{"dep":"https://github.com/org/repo.git"}',
  },
  {
    rule: 'npm (package.json oauth 256-char exact)',
    file: 'package.json',
    pos: j('{"dep":"https://', rep('a', 255), '.', ':x-oauth-basic@', 'github.com/org/repo.git"}\n'),
    neg: j('{"dep":"https://', rep('a', 256), '.', ':x-oauth-basic@', 'github.com/org/repo.git"}\n'),
  },
  {
    rule: 'slack (token)',
    file: 'slack_tok.txt',
    pos: j('SLACK=', 'xoxb', '-1234567890-1234567890-AbCdEfGhIjKlMnOpQrStUvWx'),
    neg: j('SLACK=', 'xoxb', '-singleonly'),
  },
  {
    rule: 'slack (webhook)',
    file: 'slack_hook.txt',
    pos: j('https://hooks.', 'slack.com/services/', 'T01234567/B01234567/AbCdEfGhIjKlMnOp1234'),
    neg: 'https://hooks.slack.com/services/invalid',
  },
  {
    rule: 'basicauth',
    file: 'basicauth.txt',
    pos: j('https://', 'realuser99', ':', 's3cr3tP4ss99', '@api.example.com/v1'),
    neg: j('https://', 'myusername', ':', 'password', '@api.example.com/v1'),
  },
  {
    rule: 'openai (classic)',
    file: 'openai_old.txt',
    pos: j('sk-', rep('Ab12c', 4), 'T3BlbkFJ', rep('Zy98x', 4)),
    neg: j('sk-', rep('Ab12c', 3), 'T3BlbkFJ', rep('Zy98x', 4)),
  },
  {
    rule: 'openai (proj)',
    file: 'openai_proj.txt',
    pos: j('sk-proj-', rep('Ab12_-', 9), 'Ab12', 'T3BlbkFJ', rep('Zy98_-', 9), 'Zy98'),
    neg: j('sk-proj-', rep('Ab12_-', 5), 'T3BlbkFJ', rep('Zy98_-', 5)),
  },
  {
    rule: 'anthropic',
    file: 'anthropic.txt',
    pos: j('sk-ant-api', '03-', rep('Ab12Cd34_-', 9), 'XYZ', 'AA'),
    neg: j('sk-ant-api', '03-', rep('Ab12Cd34_-', 9), 'XYZ', 'BB'),
  },
  {
    rule: 'groq',
    file: 'groq.txt',
    pos: j('gsk', '_', rep('aB12', 13)),
    neg: j('gsk', '_', rep('aB12', 12)),
  },
  {
    rule: 'huggingface',
    file: 'hf.txt',
    pos: j('hf', '_', rep('AbCdEfGhIjKlMnOpQr', 1), 'StUvWxYzAbCdEfGh'),
    neg: j('hf', '_', rep('Ab12', 8), '99'),
  },
  {
    rule: 'linear',
    file: 'linear.txt',
    pos: j('lin_api', '_', rep('aB12_cD3', 5)),
    neg: j('lin_api', '_', rep('aB12', 4)),
  },
  {
    rule: 'notion',
    file: 'notion.txt',
    pos: j('ntn', '_', '12345678901', rep('Ab12c', 7)),
    neg: j('ntn', '_', 'abcdefghijk', rep('Ab12c', 7)),
  },
  {
    rule: 'privatekey',
    file: 'key.pem',
    pos: makePemKey('RSA '),
    neg: j('-----BEGIN ', 'RSA PRIVATE KEY-----\n', rep('x', 120), '\n-----END ', 'RSA PRIVATE KEY-----\n'),
  },
  {
    rule: 'sendgrid',
    file: 'sendgrid.txt',
    pos: j('SG', '.', rep('aB12', 5), 'cd', '.', rep('eF34', 5), '-', rep('gH56', 5), 'ij'),
    neg: j('SG', '.', rep('aB12', 5), '.', rep('eF34', 5)),
  },
  {
    rule: 'shopify',
    file: 'shopify.txt',
    pos: j('shpat', '_', rep('aB12', 9)),
    neg: j('shpat', '_', rep('aB12', 5)),
  },
  {
    rule: 'stripe',
    file: 'stripe.txt',
    pos: j('sk_live', '_', rep('aB12', 7)),
    neg: j('sk_live', '_', rep('aB12', 4)),
  },
  {
    rule: 'github (classic)',
    file: 'gh_classic.txt',
    pos: j('ghp', '_', rep('aB12c3', 6)),
    neg: j('x', 'ghp', '_', rep('aB12c3', 6)),
  },
  {
    rule: 'github (fine-grained)',
    file: 'gh_pat.txt',
    pos: j('github_pat', '_', rep('aB12c3d4e5', 8), 'xy'),
    neg: j('github_pat', '_', rep('aB12c3d4e5', 4)),
  },
  {
    rule: 'github (app jwt)',
    file: 'gh_jwt.txt',
    pos: j('ghs', '_123456_', 'eyJhbGciOiJSUzI1NiJ9', '.', 'eyJzdWIiOiIxMjM0NTY3ODkwIn0', '.', 'signature123456'),
    neg: j('ghs', '_123456_notajwt'),
  },
  {
    rule: 'gitlab',
    file: 'gitlab.txt',
    pos: j('glpat', '-', rep('aB12_-', 4)),
    neg: j('glpat', '-', rep('aB12', 3)),
  },
  {
    rule: 'grafana (cloud)',
    file: 'grafana_c.txt',
    pos: j('glc', '_', 'eyJ', rep('aB12', 9), '=='),
    neg: j('glc', '_', rep('aB12', 4)),
  },
  {
    rule: 'grafana (service acct)',
    file: 'grafana_sa.txt',
    pos: j('glsa', '_', rep('aB12', 8), '_', 'deadbeef'),
    neg: j('glsa', '_', rep('aB12', 8), '_', 'zzzzzzzz'),
  },
  {
    rule: '1password',
    file: 'onepass.txt',
    pos: make1PasswordToken(),
    neg: j('ops', '_ey', rep('A', 120), 'fQ'),
  },
  {
    rule: 'database-connection-string',
    file: 'db.txt',
    pos: j('postgres://', 'appuser', ':', 'Sup3rS3cr3t!', '@db.internal:5432/prod'),
    neg: j('postgres://', 'appuser', ':', 'password', '@db.internal:5432/prod'),
  },
  {
    rule: 'hashicorp-vault',
    file: 'vault.txt',
    pos: j('hvs', '.', rep('aB12cD34_-', 9), 'xyz'),
    neg: j('hvs', '.', rep('aB12cD34_-', 5)),
  },
  {
    rule: 'vercel',
    file: 'vercel.txt',
    pos: j('vcp', '_', rep('aB12', 6)),
    neg: j('vcp', '_', rep('aB12', 3)),
  },
  {
    rule: 'databricks',
    file: 'databricks.txt',
    pos: j('dapi', rep('0123456789abcdef', 2), '-2'),
    neg: j('dapi', rep('0123456789abcdef', 1)),
  },
  {
    rule: 'docker',
    file: 'docker.txt',
    pos: j('dckr_pat', '_', rep('aB12_-', 4), 'xyz'),
    neg: j('dckr_pat', '_', rep('aB12_-', 3)),
  },
  {
    rule: 'figma',
    file: 'figma.txt',
    pos: j('figd', '_', rep('aB12cD34_-', 4), 'xy'),
    neg: j('figd', '_', rep('aB12cD34_-', 2)),
  },
  {
    rule: 'cloudflare',
    file: 'cloudflare.txt',
    pos: j('cfut', '_', rep('aB12cD34', 5), '1a2b3c4d'),
    neg: j('cfut', '_', rep('aB12cD34', 5), '1A2B3C4D'),
  },
  {
    rule: 'tailscale',
    file: 'tailscale.txt',
    pos: j('tskey', '-auth-', 'k1234567890', '-', rep('aB12', 5)),
    neg: j('tskey', '-auth-', 'short', '-', rep('aB12', 5)),
  },
  {
    rule: 'filter-comments (disable-next-line)',
    file: 'comment_next.txt',
    pos: j('// secretlint-disable-next-line @secretlint/secretlint-rule-stripe\n', 'ghp', '_', rep('aB12c3', 6), '\n'),
    neg: j('// secretlint-disable-next-line\n', 'ghp', '_', rep('aB12c3', 6), '\n'),
  },
  {
    rule: 'filter-comments (disable-line + disable/enable)',
    file: 'comment_block.txt',
    pos: j('// secretlint-disable\nok\n// secretlint-enable\n', 'ghp', '_', rep('aB12c3', 6), '\n'),
    neg: j('val=', 'ghp', '_', rep('aB12c3', 6), ' // secretlint-disable-line\n'),
  },
  {
    rule: 'filter-comments (EOF no newline LF)',
    file: 'comment_eof_lf.txt',
    pos: j('// secretlint-disable-next-line\nt=', 'ghp', '_', rep('aB12c3', 6)),
    neg: j('// secretlint-disable-next-line\nt=', 'ghp', '_', rep('aB12c3', 6), '\n'),
  },
  {
    rule: 'filter-comments (EOF no newline CRLF)',
    file: 'comment_eof_crlf.txt',
    pos: j('// secretlint-disable-next-line\r\nt=', 'ghp', '_', rep('aB12c3', 6)),
    neg: j('// secretlint-disable-next-line\r\nt=', 'ghp', '_', rep('aB12c3', 6), '\r\n'),
  },
  {
    rule: 'filter-comments (EOF 1-line disable-line)',
    file: 'comment_eof_1line.txt',
    pos: j('t=', 'ghp', '_', rep('aB12c3', 6), ' // secretlint-disable-line'),
    neg: j('t=', 'ghp', '_', rep('aB12c3', 6), ' // secretlint-disable-line\n'),
  },
  {
    rule: 'filter-comments (EOF no newline UTF-16 LE)',
    file: 'comment_eof_u16.txt',
    pos: Buffer.concat([Buffer.from([0xFF, 0xFE]), Buffer.from(j('// secretlint-disable-next-line\nt=', 'ghp', '_', rep('aB12c3', 6)), 'utf16le')]),
    neg: Buffer.concat([Buffer.from([0xFF, 0xFE]), Buffer.from(j('// secretlint-disable-next-line\nt=', 'ghp', '_', rep('aB12c3', 6), '\n'), 'utf16le')]),
  },
];

function runBoth(dir, fileName, content) {
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  if (Buffer.isBuffer(content)) {
    fs.writeFileSync(path.join(dir, fileName), content);
  } else {
    fs.writeFileSync(path.join(dir, fileName), content, 'utf8');
  }
  const rmOut = path.join(dir, '_rm.xml');
  const bmOut = path.join(dir, '_bm.xml');
  const env = { ...process.env, REPOMIX_TOKEN_CACHE: '0' };
  execFileSync('node', [REPOMIX_BIN, dir, '-o', rmOut, '-i', '_rm.xml,_bm.xml'], { env, stdio: 'pipe' });
  execFileSync(BLOODMIX_BIN, [dir, '-o', bmOut], { env, stdio: 'pipe' });
  const rmXml = fs.readFileSync(rmOut, 'utf8');
  const bmXml = fs.readFileSync(bmOut, 'utf8');
  const tag = `<file path="${fileName}">`;
  return {
    rmFlagged: !rmXml.includes(tag),
    bmFlagged: !bmXml.includes(tag),
  };
}

fs.mkdirSync(BASE_DIR, { recursive: true });
const RUN_DIR = fs.mkdtempSync(path.join(BASE_DIR, '.bloodmix-secret-corpus-'));

let passed = 0;
let missed = 0;
let fpDiffs = 0;

try {
  for (let idx = 0; idx < CASES.length; idx++) {
    const c = CASES[idx];
    const posDir = path.join(RUN_DIR, `c${idx}_pos`);
    const negDir = path.join(RUN_DIR, `c${idx}_neg`);
    const posRes = runBoth(posDir, c.file, c.pos);
    const negRes = runBoth(negDir, c.file, c.neg);
    const posOk = posRes.rmFlagged === true && posRes.bmFlagged === true;
    const negOk = negRes.rmFlagged === false && negRes.bmFlagged === false;
    if (posRes.rmFlagged && !posRes.bmFlagged) missed++;
    if (!posOk || !negOk) fpDiffs++;
    if (posOk && negOk) passed++;
    console.log(
      `${posOk && negOk ? 'PASS' : 'DIFF'} | ${c.rule.padEnd(46)} | pos: rm=${posRes.rmFlagged} bm=${posRes.bmFlagged} | neg: rm=${negRes.rmFlagged} bm=${negRes.bmFlagged}`
    );
  }
} finally {
  fs.rmSync(RUN_DIR, { recursive: true, force: true });
}
console.log(`\nSUMMARY: ${passed}/${CASES.length} exact match | missed_detections=${missed} | diffs=${fpDiffs}`);
process.exit(missed === 0 && fpDiffs === 0 ? 0 : 1);
