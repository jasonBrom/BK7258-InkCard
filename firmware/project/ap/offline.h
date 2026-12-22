#pragma once
#include "inference.h"
/* Only the foreground owns SD and the heater. Paired transports exchange
 * small requests and snapshots with it through the job mailbox. */
enum { JOB_IDLE, JOB_QUEUED, JOB_RUNNING, JOB_REST, JOB_DONE, JOB_CANCELLED, JOB_FAILED };
enum { J_WAIT, J_BEGIN, J_END };
void job_reply(uint8_t frame[192]);
bool job_busy(void);
bool job_cancelled(void);
void job_cancel(void);
unsigned job_tick(bool idle,bool usb,unsigned mv,inference_t *r);
bool job_record(const inference_t *r,const hp_wire_t *wire);
void job_finish(inference_t *r);
