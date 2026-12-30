# Kosovo legal-source register (Phase 1 discovery)

**Checked:** 2026-12-30 (UTC timestamp to be captured by the implementation's verification workflow).  
**Scope:** official Gazette metadata and source links reviewed for architecture. This register does not activate offence mappings, quote offence provisions, or establish an authority's competence. Exact provision verification remains a required legal-review step.

| Act / instrument | Gazette record | Publication / change notes verified from Gazette metadata | Phase 1 status |
|---|---|---|---|
| Law No. 08/L-186 on Road Traffic Rules (Albanian title: Ligji Nr. 08/L-186 për Rregullat e Trafikut Rrugor) | https://gzk.rks-gov.net/ActDocumentDetail.aspx?ActID=87975 | Official Gazette no. 6/2024, published 2024-03-18. The Gazette relationship metadata identifies it as replacing the preceding 05/L-088 regime and amendments. | Act identity/date verified; effective date and exact articles/paragraphs to be checked in full text and transitional provisions before mapping. |
| Law No. 06/L-082 on Protection of Personal Data | https://gzk.rks-gov.net/ActDetail.aspx?ActID=18616&langid=2 | Published 2019-02-25; Gazette record says it repealed Law 03/L-172. Its Gazette relationship list also identifies Regulation (MLGA) No. 02/2026 on Protection of Personal Data, published 2026-07-30. | Act identity/date and principal data-protection duties verified at source level. The 2026 regulation is a candidate secondary instrument; its text, scope, current applicability, amendments, and deployment-specific obligations still require legal review. |
| Administrative Instruction (MIA) No. 05/2023 on Minor Offence Procedures, as amended by MIA No. 09/2024 | https://gzk.rks-gov.net/ActDetail.aspx?ActID=98063 | Gazette record says 09/2024 amends/supplements 05/2023, published 2024-10-11; it lists 08/L-186 as a legal basis. | Candidate procedural source; verify consolidated current text, scope, and enforcement actor before use. |
| Prishtina Regulation 01-030/01-168270/26 on organization and use of municipal parking | https://gzk.rks-gov.net/ActDetail.aspx?ActID=127287 | Gazette metadata shows publication 2026-12-15 and replacement of 01-030/01-236535/23. | Current municipal parking instrument at checked date by Gazette metadata; exact clauses, geographic applicability, effective date, and any litigation/changes still require source review. |
| Supreme Court judgment P.A. No. 02/2025 affecting the prior Prishtina parking regulation | https://gzk.rks-gov.net/ActDetail.aspx?ActID=105719 | Gazette metadata identifies partial annulment of the 2023 parking regulation; the 2026 regulation later replaces it. | Historical change-control signal; legal reviewer must determine residual effect and applicability; no old provision is eligible for automatic mapping. |
| Law No. 05/L-031 on General Administrative Procedure (candidate current general procedure act) | https://gzk.rks-gov.net/ActDetail.aspx?ActID=12559 | Published 2016-06-21; Gazette metadata expressly says it repealed 02/L-28. | Act identity/date and predecessor relationship verified; exact current provision applicability and amendments require legal review; no provision mappings. |

## Verification procedure required before enabling rules

1. Retrieve the official full text and every Gazette-listed amending, repealing, annulment, and relevant secondary instrument.
2. Record exact act/article/paragraph/subparagraph, source URL, language/version, publication and effective intervals, amendment chain, source digest, verification timestamp, and reviewer identity.
3. Confirm the rule concerns the actual observed conduct and that the camera's zone restriction is validly established for the location/time; do not infer this from polygon geometry alone.
4. Confirm statutory exceptions, competent enforcement authority, procedure, and current penalty conditions independently.
5. Mark the provision/rule `VERIFIED` only after review. Until then persist `LEGAL_REFERENCE_UNVERIFIED`, with no fine amount and no enforcement recommendation.

## Initial legal interpretation constraints

- The 30-second dwell threshold is a computer-vision engineering parameter, not a legal threshold.
- An image, plate read, or technical classification is not itself a final legal determination.
- A verified legal basis does not establish that a specific vehicle committed an offence; exceptions, identity/plate uncertainty, signage, time, and procedure remain reviewable facts.
- Do not issue or transmit fines from this product. Any later official notice or administrative act must be produced by an authorized procedure outside this candidate-review core.
- Personal data processing requires a documented lawful purpose and basis; camera ownership alone is not authority. Retention, notice, rights, access, impact assessment, and controller/processor duties must be assessed for the actual deployment.
