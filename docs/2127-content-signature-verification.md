# 2127 encrypted content verification backport

Upstream: [Azahar #2753](https://github.com/azahar-emu/azahar/pull/2753), PabloMK7.

This backport implements the official certificate chain and checks for authorized encrypted CIA/CDN imports, including ticket, TMD, content hashes and NCCH signatures. Existing decryption authorization is retained; decrypted CIA import is not intentionally subjected to the new signature policy. The original upstream protected trust-anchor configuration and built-in key blob update are included. No keys or signatures are bypassed.

Fork adaptations: retain AM's existing title scan in place of the not-yet-backported ROM Bundle initialization; preserve GPLv3 license paths. Preserve loaded certificate signed padding, reject malformed RSA/ECC inputs, cap certificate store reads, and add synthetic parser/verification tests. Existing CIA size limits, bounds checks and abort cleanup from the 2126.2 backport are retained.

Validation required before merge/release: build with and without built-in key blob, developer/release configuration, synthetic tests, legitimate authorized downloads and updates, decrypted CIA import, rejection of modified ticket/TMD/content, missing roots, and interrupted imports. Test on disposable NAND/SD profiles; Level256 plugin signing is separate and unchanged. No runtime verification yet.
