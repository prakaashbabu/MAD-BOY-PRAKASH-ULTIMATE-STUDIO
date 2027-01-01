# Chamber Assistant workspace safety and command integration

The Chamber Assistant workspace is an explicitly selected, existing directory. Initialization rejects missing paths, regular files and a symbolic-link root before creating the four managed areas (BOSS-1, BOSS-2, BOSS-3 and Shared).

Every relative path is checked component by component. Parent traversal, absolute paths, dot segments and symbolic links inside the workspace are rejected; this prevents a lexically in-root path from redirecting reads or writes to an external target. The same resolver is used by listing, text preview, folder creation, direct text creation, auto-naming, batch creation and file transfer.

ChamberAssistantServiceTests now exercises the real Office message path (BOSS-2 command -> Chamber Assistant worker -> BOSS-2 report) for CREATE, READ, LIST, scoped BOSS-3 writes and history, CREATE_AUTO, and BATCH_CREATE. It also checks overwrite refusal, unsupported extensions, traversal rejection, non-directory roots and symbolic-link escapes. These are automated core tests; they do not replace the final manual host/FL Studio acceptance session.

Limits remain explicit: text preview and single text creation are capped at 1 MiB, batch creation at 50 files / 10 MiB total, and file transfers at 400 MiB.
