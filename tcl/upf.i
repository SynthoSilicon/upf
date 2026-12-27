// upf's SWIG declarations, %include'd into the le_tcl module (TCL_SWIG).
// These take and return plain C types; the procs in tcl/upf.tcl wrap them.
// A function returning int returns 0 on success and 1 on failure, with the
// reason in upf_last_error_cmd().
%{
const char *upf_command_names_cmd();
int upf_begin_cmd();
int upf_exec_cmd(const char *source, int continue_on_error, const char *cmdline);
int upf_scopes_cmd();
int upf_set_scopes_cmd(const char *current, const char *root);
int upf_find_scope_cmd(const char *name);
int upf_finish_file_cmd(const char *file);
const char *upf_last_error_cmd();
const char *upf_last_result_cmd();
const char *upf_take_messages_cmd();
%}

const char *upf_command_names_cmd();
int upf_begin_cmd();
int upf_exec_cmd(const char *source, int continue_on_error, const char *cmdline);
int upf_scopes_cmd();
int upf_set_scopes_cmd(const char *current, const char *root);
int upf_find_scope_cmd(const char *name);
int upf_finish_file_cmd(const char *file);
const char *upf_last_error_cmd();
const char *upf_last_result_cmd();
const char *upf_take_messages_cmd();
