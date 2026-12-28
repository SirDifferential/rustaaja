# PR-05 proofreading experiments A–G

**The best tested configuration was F with the whole 241-word scene.** Grouping checks into six requests per sweep and returning sentence numbers cut Gemma 4 26B time from 225.8 to 43.7 seconds and 31B time from 770.4 to 96.3 seconds. On this scene, 31B selected only the suspected typo. The 26B model selected two other sentences too.

## Scope and method

This comparison uses the [RTX 3070 setup and baseline](05_LOCAL_INFERENCE.md#rtx-3070-trial) and the same [public scene](../../../examples/wanderers-journal-2/manuscript/part-one/chapter-04/scene-02.txt). The scene contains eight paragraphs and 23 sentences. The known target is sentence 20 on line 11. The source SHA-256 matched before and after the trials. This is a development sample, too small for a production accuracy estimate.

The temporary offline benchmark harness sent requests over a private Unix socket to llama-server 7b923e6 on an i7-12700 with eight CPU threads and a 30 GiB container limit. Models ran separately. Gemma 4 26B-A4B IT UD-Q4_K_M used automatic fitting with a 1,024 MiB margin. The server placed some tensors from 27 layers in CPU memory. Gemma 4 31B IT Q4_K_M used 16 GPU layers. Both used a 2,048-token context, batch and microbatch 128, one slot, no repacking, reasoning or context shifting, temperature 0.1 and a 384-token reply limit. The two sweeps used forward and reverse inspection instructions with seeds 42 and 43. Each request received only the current input and instructions. Only G enabled prefix reuse.

For A, the 144 scene responses came from the prior GPU run. A's labelled examples and all other experiments ran afresh. Each model completed 378 new requests in plan order with normal stop reasons. Maximum reported prompt length was 1,276 tokens. No timeouts, crashes or cgroup out-of-memory events occurred. One grouped JSON reply reached the eight-finding limit. Treat that reply as potentially incomplete. Times sum request wall durations, excluding startup, retries and verification. The original probe used curl and the temporary harness used a local HTTP client. There was one timed run per configuration. No application or manuscript changes were needed.

## A–D and F–G on the scene

Each row covers the entire scene twice. Split means two successive windows of 111 and 130 words. Whole means one 241-word window. Hits count sweeps selecting sentence 20 in the real-word substitution check or its group. Other counts distinct additional sentences selected across any check in either sweep. These are review candidates, not independently confirmed false positives. Pairs list 26B first, then 31B.

| Experiment | Windows | Requests | 26B seconds | 31B seconds | Hits out of 2 | Other sentences |
| --- | --- | ---: | ---: | ---: | --- | --- |
| A · 18 checks, JSON | Split | 72 | 225.8 | 770.4 | 2 / 2 | 8 / 1 |
| B · zero or nonempty JSON | Split | 72 | 253.8 | 1276.9 | 2 / 2 | 10 / 8 |
| C · 18 checks, sentence IDs | Split | 72 | 177.7 | 381.6 | 2 / 1 | 6 / 2 |
| D · six groups, JSON | Split | 24 | 80.3 | 262.2 | 2 / 2 | 4 / 1 |
| F · six groups, sentence IDs | Split | 24 | 61.0 | 129.8 | 2 / 2 | 5 / 0 |
| F · six groups, sentence IDs | Whole | 12 | 43.7 | 96.3 | 2 / 2 | 2 / 0 |
| G · F with prefix reuse | Split | 24 | 50.4 | 114.6 | 2 / 2 | 8 / 0 |
| G · F with prefix reuse | Whole | 12 | 43.4 | 96.3 | 2 / 2 | 2 / 0 |

- **A and B.** The baseline requested exact quotes and occurrences. For comparison with IDs, score a quote when it matches exactly once within its window and lies in one sentence. Ignore incorrect occurrence counts for such quotes. Exclude ambiguous, missing and cross-sentence quotes. B allowed a bare zero or a JSON object requiring at least one finding. Only 1 of 72 responses on 26B and 11 of 72 on 31B used zero. That format encouraged speculative findings. On 31B, output rose from 1,196 to 2,737 tokens. The result applies to this choice of schema and prompt.
- **C.** Number sentences from one within each window. Constrain output to zero or a comma-separated list of valid IDs and request ascending order. Map locally to the scene and deduplicate. Generation time fell from 72.7 to 3.5 seconds on 26B and from 389.5 to 23.7 seconds on 31B. The input cost of numbering and extra instructions remained.
- **D and F.** Group all 18 checks into repetition and competing verbs, omissions and incomplete sentences, word choice and prepositions, agreement and tense, possessives, and punctuation. F combines these groups with C. It identifies the group and sentence only. Further verification is necessary for precise diagnoses.
- **G.** Both split runs reused 1,192 tokens each, all on the second window within a check group. Time fell by 17% on 26B and 12% on 31B compared with F split. The 26B output changed, including three more distinct non-target sentences. Neither whole-scene run reused tokens because successive prompts changed groups. This setup did not measure cross-scene cache reuse.

## E · Window size in isolation

To isolate windowing, use C's compact format with three independent checks for repeated articles, missing words and real-word substitutions. The 111 + 130 row reuses the corresponding C requests. The two longest inputs repeat the unmodified scene in memory two or three times with distinct sentence IDs. Timings are normalized per 241 words. Hits count each target copy in each sweep. Repeated copies test coverage and throughput only. They are not independent examples.

| Window size | Requests | 26B seconds per scene | 31B seconds per scene | 26B hits | 31B hits |
| --- | ---: | ---: | ---: | ---: | ---: |
| Individual paragraphs | 48 | 75.3 | 209.6 | 2/2 | 0/2 |
| 111 + 130 words | 12 | 29.8 | 63.6 | 2/2 | 1/2 |
| 241 words | 6 | 21.7 | 47.8 | 2/2 | 2/2 |
| 482 words, repeated | 6 | 18.6 | 42.1 | 4/4 | 4/4 |
| 723 words, repeated | 6 | 18.1 | 38.4 | 6/6 | 6/6 |

Individual paragraphs took 3.5 times as long on 26B and 4.4 times as long on 31B as the intact scene. Extra calls repeated the instructions and reduced context. Test longer natural passages before choosing a larger window.

## Labelled examples

Each model also saw a separate, fixed set of twelve lines. Eight supplied examples covered repeated and split articles, competing verbs, missing be, missing predicate, missing possessive mark, an incomplete sentence and preposition choice. Four controls comprised three original scene sentences and a supplied valid preposition example. Each line had its own ID or could be identified by a unique quote. Each sweep asked eight individual checks or the four corresponding groups. E's length test used the scene only.

Score each target once per sweep under its intended category or group. A wrong-group flag cannot earn a hit. Off-target flags count other line selections per request, including genuine errors assigned to a different group. Group labels are coarser, so the scores measure whether the right line was surfaced for review. Pairs list 26B then 31B.

| Experiment | Hits out of 16 | Distinct targets out of 8 | Distinct controls flagged out of 4 | Off-target flags |
| --- | --- | --- | --- | --- |
| A | 16 / 16 | 8 / 8 | 0 / 0 | 7 / 8 |
| B | 16 / 16 | 8 / 8 | 0 / 0 | 6 / 7 |
| C | 16 / 14 | 8 / 7 | 0 / 0 | 16 / 8 |
| D | 15 / 16 | 8 / 8 | 0 / 0 | 24 / 14 |
| F | 15 / 16 | 8 / 8 | 0 / 0 | 20 / 9 |
| G | 15 / 16 | 8 / 8 | 0 / 0 | 20 / 9 |

The 31B model missed the split-article example twice in C. The 26B model missed the omitted verb *be* on the reverse sweep in D and competing verbs on the reverse sweep in F and G. Both models found all eight examples on the first F sweep. The labelled input had a high error density and included fragments. It cannot predict false alarms in a clean novel.

## Implications for overnight work

For F whole, input processing consumed 42.45 of 43.69 seconds on 26B and 91.76 of 96.32 seconds on 31B. With compact output, processing prompts now dominates. Scaling two sweeps linearly to 100,000 words gives 5.0 hours on 26B and 11.1 hours on 31B before overhead. The first 31B sweep took 48.14 seconds, equivalent to about 5.6 hours. These are projections from a single short scene.

Trial F with approximately 250-word windows bounded by sentences and tokens. Schedule a complete first sweep before optional repeats. Test selective second reads, verification and clean-window sampling within the remaining budget. Compare against longer unseen passages and representative clean chapters before adopting defaults. Preserve single-category checks for focused review. The grouped screening experiment does not change the public CLI or approved check catalogue.
