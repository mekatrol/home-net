<script setup lang="ts">
import { onMounted, onUnmounted } from 'vue'
import { storeToRefs } from 'pinia'

import { useRedirectStore } from '@/stores/redirects'
import type { EmailWorkerStatus } from '@/stores/redirects'

const redirectStore = useRedirectStore()

const {
  dropSpam,
  droppedCleanerEnabled,
  emailPollerEnabled,
  emailSettingsError,
  emailSettingsSuccess,
  emailWorkerStatus,
  inboxProcessorEnabled,
  metadataCleanerEnabled,
  processedSenderEnabled,
  processingProcessorEnabled,
  savingEmailSettings,
  sentCleanerEnabled,
} = storeToRefs(redirectStore)

const { loadEmailSettings, loadEmailWorkerStatus, saveEmailSettings } = redirectStore

let workerStatusTimer: number | null = null

function refreshAdminData(): void {
  void loadEmailSettings()
  void loadEmailWorkerStatus()
}

function workerStatus(id: string): EmailWorkerStatus | undefined {
  return emailWorkerStatus.value.find((worker) => worker.id === id)
}

onMounted(() => {
  refreshAdminData()
  workerStatusTimer = window.setInterval(() => {
    void loadEmailWorkerStatus()
  }, 2000)
})

onUnmounted(() => {
  if (workerStatusTimer !== null) {
    window.clearInterval(workerStatusTimer)
    workerStatusTimer = null
  }
})
</script>

<template>
  <p v-if="emailSettingsError" class="message error section-message">{{ emailSettingsError }}</p>
  <p v-if="emailSettingsSuccess" class="message success section-message">
    {{ emailSettingsSuccess }}
  </p>

  <section class="panel">
    <div class="section-header">
      <div>
        <h2>Admin settings</h2>
        <p>System-wide email processing options.</p>
      </div>
      <div class="auth-actions">
        <button class="secondary" @click="refreshAdminData">Reload</button>
        <button @click="saveEmailSettings" :disabled="savingEmailSettings">Save settings</button>
      </div>
    </div>

    <label class="toggle-row">
      <input v-model="dropSpam" type="checkbox" />
      <span>
        <strong>Send detected spam to dropped</strong>
        <small>Resumed dropped emails bypass spam quarantine once so false positives can be delivered.</small>
      </span>
    </label>
  </section>

  <section class="panel">
    <div class="section-header">
      <div>
        <h2>Email workers</h2>
        <p>Pause processing stages before migrating this container.</p>
      </div>
      <div class="auth-actions">
        <button class="secondary" @click="refreshAdminData">Reload</button>
        <button @click="saveEmailSettings" :disabled="savingEmailSettings">Save settings</button>
      </div>
    </div>

    <div class="toggle-list">
      <label class="toggle-row">
        <input v-model="emailPollerEnabled" type="checkbox" />
        <span>
          <strong>Fetch upstream mail</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('email_poller')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('email_poller')?.processing ?? 0 }}</span>
            <span :class="workerStatus('email_poller')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('email_poller')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Reads POP3 mail and writes new messages into inbox.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="inboxProcessorEnabled" type="checkbox" />
        <span>
          <strong>Move inbox to processing</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('inbox_processor')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('inbox_processor')?.processing ?? 0 }}</span>
            <span :class="workerStatus('inbox_processor')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('inbox_processor')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Moves fetched messages from inbox to processing.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="processingProcessorEnabled" type="checkbox" />
        <span>
          <strong>Run mail processors</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('processing_processor')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('processing_processor')?.processing ?? 0 }}</span>
            <span
              :class="workerStatus('processing_processor')?.idle ? 'status-idle' : 'status-busy'"
            >
              {{ workerStatus('processing_processor')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Runs drop, spam and redirect checks, then moves messages onward.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="processedSenderEnabled" type="checkbox" />
        <span>
          <strong>Forward processed mail</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('processed_sender')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('processed_sender')?.processing ?? 0 }}</span>
            <span :class="workerStatus('processed_sender')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('processed_sender')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Sends processed messages to the configured catchall destination.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="sentCleanerEnabled" type="checkbox" />
        <span>
          <strong>Clean sent mail</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('sent_cleaner')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('sent_cleaner')?.processing ?? 0 }}</span>
            <span :class="workerStatus('sent_cleaner')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('sent_cleaner')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Deletes sent messages after the configured retention period.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="droppedCleanerEnabled" type="checkbox" />
        <span>
          <strong>Clean dropped mail</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('dropped_cleaner')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('dropped_cleaner')?.processing ?? 0 }}</span>
            <span :class="workerStatus('dropped_cleaner')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('dropped_cleaner')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Deletes dropped messages after the configured retention period.</small>
        </span>
      </label>

      <label class="toggle-row">
        <input v-model="metadataCleanerEnabled" type="checkbox" />
        <span>
          <strong>Clean orphaned metadata</strong>
          <span class="worker-counts">
            <span>Pending {{ workerStatus('metadata_cleaner')?.pending ?? 0 }}</span>
            <span>Processing {{ workerStatus('metadata_cleaner')?.processing ?? 0 }}</span>
            <span :class="workerStatus('metadata_cleaner')?.idle ? 'status-idle' : 'status-busy'">
              {{ workerStatus('metadata_cleaner')?.idle ? 'Idle' : 'Busy' }}
            </span>
          </span>
          <small>Removes metadata files whose email files no longer exist.</small>
        </span>
      </label>
    </div>
  </section>
</template>
