# Chamber Assistant managed-directory and audit-link hardening

Workspace initialization now rejects symbolic links at every Office-managed
area and History directory, including links that already exist before the
workspace is initialized. It verifies the created entries remain directories
and are not links before marking the workspace ready.

Scoped command auditing resolves
`<AREA>/History/assistant-history.log` through the same component-by-component
safe-path resolver used for user files. A redirected history file is rejected;
the assistant does not append audit records outside the selected workspace.
Failure to append the audit record also stops the scoped command rather than
silently proceeding without its audit trail.

Regression coverage includes a pre-seeded BOSS-area link to an external folder
and a History log link to an external file. These tests are conditional on the
Windows/Linux runner permitting symbolic-link creation. Native build and test
execution are still required to confirm the changes.
