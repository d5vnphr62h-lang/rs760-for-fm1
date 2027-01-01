# S-760 Partial decoder CI validation

Date: 2027-01-01  
Repository: `d5vnphr62h-lang/rs760-for-fm1`  
Branch: `work/s760-partial-smt-parameter-decoder-2027-01-01`  
Commit tested: `975cbfd33e6cc2275b1222458a3d1a2a4c1c0291`

## Workflow trigger correction

The existing `.github/workflows/s760-cdrom-graph-tests.yml` branch filters excluded the decoder branch and PR base branch. The workflow was updated to include `work/s760-*` pushes and PRs targeting `docs/s760-smt-semantics-evidence-2027-01-01`.

## CI result

<https://github.com/d5vnphr62h-lang/rs760-for-fm1/actions/runs/53200700747>

- Workflow: S-760 CD-ROM graph decoder tests
- Run: #120
- Event: push
- Job: `mr25a-graph`
- Result: success
- Command: `python -m unittest discover -s tests -p 'test_s760_cdrom_graph.py' -v`
- Result: **11 tests passed, 0 failures, 0 errors**

The passing tests cover complete graph path/key-zone reconstruction, component SMT decoding, global Partial/TVF/TVA/LFO decoding, truncated component rejection, unresolved raw Pan/filter-mode value preservation, invalid object-reference rejection, parameter-name mismatch and invalid directory tags.

## Earlier failed run

The first triggered run (#118, commit `423b2d1cd33cdcf8eaf8c59e931db95b6439afa5`) failed during test-module import because the newly appended regression method was placed after the `if __name__ == "__main__"` block and had unexpected indentation. The method was moved inside the test class. Run #120 on the corrected commit passed all 11 tests.

## Scope

This is the focused synthetic MR25A decoder test workflow only. It is not the full repository test suite, does not execute the decoder against the 606 MB ISO in CI, and does not validate S-760 hardware playback. The independent local source-image structural revalidation is documented separately in `source-image-verification-2027-01-01.md`.
