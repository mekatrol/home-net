import { computed, ref } from 'vue'
import { defineStore } from 'pinia'

export type RedirectRuleType = 'exact' | 'regex'
export type RedirectRuleDirection = 'from' | 'to'

export interface RedirectRule {
  type: RedirectRuleType
  direction?: RedirectRuleDirection
  value: string
}

export interface RedirectEntry {
  catchall_email: string
  rules: RedirectRule[]
}

export interface DroppedEmailEntry {
  filename: string
  recipient: string
  sender: string
  received_at: string
}

export interface EmailWorkerStatus {
  id: string
  label: string
  enabled: boolean
  pending: number
  processing: number
  idle: boolean
  note: string
}

interface RedirectApiResponse {
  redirects: RedirectEntry[]
}

interface DroppedEmailApiResponse {
  emails: DroppedEmailEntry[]
}

interface EmailSettingsApiResponse {
  drop_spam: boolean
  email_poller_enabled: boolean
  inbox_processor_enabled: boolean
  processing_processor_enabled: boolean
  processed_sender_enabled: boolean
  sent_cleaner_enabled: boolean
  dropped_cleaner_enabled: boolean
  metadata_cleaner_enabled: boolean
}

interface EmailWorkerStatusApiResponse {
  workers: EmailWorkerStatus[]
}

interface DeleteDroppedEmailApiResponse {
  deleted: string[]
  skipped: string[]
}

interface ContinueDroppedEmailApiResponse {
  continued: string[]
  skipped: string[]
}

const TOKEN_STORAGE_KEY = 'redirect-manager-token'
const API_BASE_URL = __API_BASE_URL__

function apiUrl(path: string): string {
  return `${API_BASE_URL}${path}`
}

function createEmptyRule(): RedirectRule {
  return {
    type: 'exact',
    direction: 'to',
    value: '',
  }
}

function createEmptyRedirect(): RedirectEntry {
  return {
    catchall_email: '',
    rules: [createEmptyRule()],
  }
}

function cloneRedirectEntry(redirect: RedirectEntry): RedirectEntry {
  return {
    catchall_email: redirect.catchall_email ?? '',
    rules: Array.isArray(redirect.rules)
      ? redirect.rules.map((rule) => ({
          type: rule.type === 'regex' ? 'regex' : 'exact',
          direction:
            rule.direction === 'from' || rule.direction === 'to' ? rule.direction : undefined,
          value: rule.value ?? '',
        }))
      : [],
  }
}

function cloneDroppedEmailEntry(email: DroppedEmailEntry): DroppedEmailEntry {
  return {
    filename: email.filename ?? '',
    recipient: email.recipient ?? '',
    sender: email.sender ?? '',
    received_at: email.received_at ?? '',
  }
}

async function readError(response: Response): Promise<string> {
  try {
    const payload = (await response.json()) as Record<string, string>
    return payload.error ?? payload.reason ?? response.statusText
  } catch {
    return response.statusText
  }
}

export const useRedirectStore = defineStore('redirects', () => {
  const token = ref<string>(localStorage.getItem(TOKEN_STORAGE_KEY) ?? '')
  const redirects = ref<RedirectEntry[]>([])
  const droppedEmails = ref<DroppedEmailEntry[]>([])
  const emailWorkerStatus = ref<EmailWorkerStatus[]>([])
  const dropSpam = ref(false)
  const emailPollerEnabled = ref(true)
  const inboxProcessorEnabled = ref(true)
  const processingProcessorEnabled = ref(true)
  const processedSenderEnabled = ref(true)
  const sentCleanerEnabled = ref(true)
  const droppedCleanerEnabled = ref(true)
  const metadataCleanerEnabled = ref(true)
  const hasLoaded = ref(false)
  const loading = ref(false)
  const saving = ref(false)
  const savingEmailSettings = ref(false)
  const deletingDroppedEmails = ref(false)
  const continuingDroppedEmails = ref(false)
  const error = ref('')
  const success = ref('')
  const emailSettingsError = ref('')
  const emailSettingsSuccess = ref('')

  const summary = computed(() => {
    const catchallCount = redirects.value.length
    const ruleCount = redirects.value.reduce((count, redirect) => count + redirect.rules.length, 0)
    return `${catchallCount} destinations, ${ruleCount} rules, ${droppedEmails.value.length} dropped`
  })

  const isAuthenticated = computed(() => hasLoaded.value && Boolean(token.value))

  function clearMessages(): void {
    error.value = ''
    success.value = ''
    emailSettingsError.value = ''
    emailSettingsSuccess.value = ''
  }

  function authHeaders(): HeadersInit {
    return token.value
      ? {
          Authorization: `Bearer ${token.value}`,
          'Content-Type': 'application/json',
        }
      : { 'Content-Type': 'application/json' }
  }

  async function loadRedirects(): Promise<boolean> {
    try {
      const response = await fetch(apiUrl('/api/redirects'), {
        headers: authHeaders(),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as RedirectApiResponse
      redirects.value = payload.redirects.map(cloneRedirectEntry)
      return true
    } catch (err) {
      error.value = err instanceof Error ? err.message : 'Failed to load redirects.'
      return false
    }
  }

  async function loadDroppedEmails(): Promise<boolean> {
    try {
      const response = await fetch(apiUrl('/api/dropped-emails'), {
        headers: authHeaders(),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as DroppedEmailApiResponse
      droppedEmails.value = payload.emails.map(cloneDroppedEmailEntry)
      return true
    } catch (err) {
      error.value = err instanceof Error ? err.message : 'Failed to load dropped emails.'
      return false
    }
  }

  async function loadEmailSettings(): Promise<boolean> {
    try {
      const response = await fetch(apiUrl('/api/email-settings'), {
        headers: authHeaders(),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as EmailSettingsApiResponse
      dropSpam.value = Boolean(payload.drop_spam)
      emailPollerEnabled.value = payload.email_poller_enabled !== false
      inboxProcessorEnabled.value = payload.inbox_processor_enabled !== false
      processingProcessorEnabled.value = payload.processing_processor_enabled !== false
      processedSenderEnabled.value = payload.processed_sender_enabled !== false
      sentCleanerEnabled.value = payload.sent_cleaner_enabled !== false
      droppedCleanerEnabled.value = payload.dropped_cleaner_enabled !== false
      metadataCleanerEnabled.value = payload.metadata_cleaner_enabled !== false
      return true
    } catch (err) {
      emailSettingsError.value =
        err instanceof Error ? err.message : 'Failed to load email settings.'
      return false
    }
  }

  async function loadEmailWorkerStatus(): Promise<boolean> {
    try {
      const response = await fetch(apiUrl('/api/email-worker-status'), {
        headers: authHeaders(),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as EmailWorkerStatusApiResponse
      emailWorkerStatus.value = Array.isArray(payload.workers)
        ? payload.workers.map((worker) => ({
            id: worker.id ?? '',
            label: worker.label ?? '',
            enabled: Boolean(worker.enabled),
            pending: Number(worker.pending) || 0,
            processing: Number(worker.processing) || 0,
            idle: Boolean(worker.idle),
            note: worker.note ?? '',
          }))
        : []
      return true
    } catch (err) {
      emailSettingsError.value =
        err instanceof Error ? err.message : 'Failed to load email worker status.'
      return false
    }
  }

  async function loadAdminData(): Promise<boolean> {
    clearMessages()
    loading.value = true
    try {
      const [redirectsLoaded, droppedLoaded, emailSettingsLoaded, workerStatusLoaded] =
        await Promise.all([
          loadRedirects(),
          loadDroppedEmails(),
          loadEmailSettings(),
          loadEmailWorkerStatus(),
        ])
      hasLoaded.value =
        redirectsLoaded && droppedLoaded && emailSettingsLoaded && workerStatusLoaded
      if (hasLoaded.value) {
        localStorage.setItem(TOKEN_STORAGE_KEY, token.value)
      }
      return hasLoaded.value
    } finally {
      loading.value = false
    }
  }

  async function saveRedirects(): Promise<void> {
    clearMessages()
    if (!hasLoaded.value) {
      error.value = 'Load the current redirects before saving changes.'
      return
    }

    saving.value = true
    try {
      const response = await fetch(apiUrl('/api/redirects'), {
        method: 'PUT',
        headers: authHeaders(),
        body: JSON.stringify({
          redirects: redirects.value.map((redirect) => ({
            catchall_email: redirect.catchall_email.trim(),
            rules: redirect.rules.map((rule) => ({
              type: rule.type,
              ...(rule.direction ? { direction: rule.direction } : {}),
              value: rule.value.trim(),
            })),
          })),
        }),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as RedirectApiResponse
      redirects.value = payload.redirects.map(cloneRedirectEntry)
      localStorage.setItem(TOKEN_STORAGE_KEY, token.value)
      success.value = 'Redirect settings saved.'
    } catch (err) {
      error.value = err instanceof Error ? err.message : 'Failed to save redirects.'
    } finally {
      saving.value = false
    }
  }

  async function saveEmailSettings(): Promise<void> {
    clearMessages()
    if (!hasLoaded.value) {
      emailSettingsError.value = 'Load the current settings before saving changes.'
      return
    }

    savingEmailSettings.value = true
    try {
      const response = await fetch(apiUrl('/api/email-settings'), {
        method: 'PUT',
        headers: authHeaders(),
        body: JSON.stringify({
          drop_spam: dropSpam.value,
          email_poller_enabled: emailPollerEnabled.value,
          inbox_processor_enabled: inboxProcessorEnabled.value,
          processing_processor_enabled: processingProcessorEnabled.value,
          processed_sender_enabled: processedSenderEnabled.value,
          sent_cleaner_enabled: sentCleanerEnabled.value,
          dropped_cleaner_enabled: droppedCleanerEnabled.value,
          metadata_cleaner_enabled: metadataCleanerEnabled.value,
        }),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as EmailSettingsApiResponse
      dropSpam.value = Boolean(payload.drop_spam)
      emailPollerEnabled.value = payload.email_poller_enabled !== false
      inboxProcessorEnabled.value = payload.inbox_processor_enabled !== false
      processingProcessorEnabled.value = payload.processing_processor_enabled !== false
      processedSenderEnabled.value = payload.processed_sender_enabled !== false
      sentCleanerEnabled.value = payload.sent_cleaner_enabled !== false
      droppedCleanerEnabled.value = payload.dropped_cleaner_enabled !== false
      metadataCleanerEnabled.value = payload.metadata_cleaner_enabled !== false
      localStorage.setItem(TOKEN_STORAGE_KEY, token.value)
      emailSettingsSuccess.value = 'Email settings saved.'
      void loadEmailWorkerStatus()
    } catch (err) {
      emailSettingsError.value =
        err instanceof Error ? err.message : 'Failed to save email settings.'
    } finally {
      savingEmailSettings.value = false
    }
  }

  async function deleteDroppedEmailSelection(filenames: string[]): Promise<void> {
    clearMessages()
    if (!filenames.length) {
      return
    }

    deletingDroppedEmails.value = true
    try {
      const response = await fetch(apiUrl('/api/dropped-emails/delete'), {
        method: 'POST',
        headers: authHeaders(),
        body: JSON.stringify({ filenames }),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as DeleteDroppedEmailApiResponse
      const deletedSet = new Set(payload.deleted)
      droppedEmails.value = droppedEmails.value.filter((email) => !deletedSet.has(email.filename))
      success.value =
        payload.deleted.length > 0
          ? `Deleted ${payload.deleted.length} dropped email${payload.deleted.length === 1 ? '' : 's'}.`
          : 'No dropped emails were deleted.'
      if (payload.skipped.length > 0) {
        error.value = `Skipped ${payload.skipped.length} file${payload.skipped.length === 1 ? '' : 's'} that could not be deleted.`
      }
    } catch (err) {
      error.value = err instanceof Error ? err.message : 'Failed to delete dropped emails.'
    } finally {
      deletingDroppedEmails.value = false
    }
  }

  async function continueDroppedEmailSelection(filenames: string[]): Promise<void> {
    clearMessages()
    if (!filenames.length) {
      return
    }

    continuingDroppedEmails.value = true
    try {
      const response = await fetch(apiUrl('/api/dropped-emails/continue'), {
        method: 'POST',
        headers: authHeaders(),
        body: JSON.stringify({ filenames }),
      })
      if (!response.ok) {
        throw new Error(await readError(response))
      }

      const payload = (await response.json()) as ContinueDroppedEmailApiResponse
      const continuedSet = new Set(payload.continued)
      droppedEmails.value = droppedEmails.value.filter((email) => !continuedSet.has(email.filename))
      success.value =
        payload.continued.length > 0
          ? `Continued processing for ${payload.continued.length} dropped email${payload.continued.length === 1 ? '' : 's'}.`
          : 'No dropped emails were continued.'
      if (payload.skipped.length > 0) {
        error.value = `Skipped ${payload.skipped.length} file${payload.skipped.length === 1 ? '' : 's'} that could not be continued.`
      }
    } catch (err) {
      error.value = err instanceof Error ? err.message : 'Failed to continue dropped emails.'
    } finally {
      continuingDroppedEmails.value = false
    }
  }

  function addRedirect(): void {
    redirects.value.push(createEmptyRedirect())
  }

  function removeRedirect(index: number): void {
    redirects.value.splice(index, 1)
  }

  function addRule(redirectIndex: number): void {
    redirects.value[redirectIndex]?.rules.push(createEmptyRule())
  }

  function removeRule(redirectIndex: number, ruleIndex: number): void {
    redirects.value[redirectIndex]?.rules.splice(ruleIndex, 1)
  }

  function signOut(): void {
    token.value = ''
    redirects.value = []
    droppedEmails.value = []
    emailWorkerStatus.value = []
    dropSpam.value = false
    emailPollerEnabled.value = true
    inboxProcessorEnabled.value = true
    processingProcessorEnabled.value = true
    processedSenderEnabled.value = true
    sentCleanerEnabled.value = true
    droppedCleanerEnabled.value = true
    metadataCleanerEnabled.value = true
    hasLoaded.value = false
    clearMessages()
    localStorage.removeItem(TOKEN_STORAGE_KEY)
  }

  return {
    addRedirect,
    addRule,
    continueDroppedEmailSelection,
    continuingDroppedEmails,
    deleteDroppedEmailSelection,
    deletingDroppedEmails,
    dropSpam,
    droppedCleanerEnabled,
    droppedEmails,
    emailPollerEnabled,
    emailSettingsError,
    emailSettingsSuccess,
    emailWorkerStatus,
    error,
    hasLoaded,
    inboxProcessorEnabled,
    isAuthenticated,
    loadAdminData,
    loadDroppedEmails,
    loadEmailSettings,
    loadEmailWorkerStatus,
    loadRedirects,
    loading,
    metadataCleanerEnabled,
    processedSenderEnabled,
    processingProcessorEnabled,
    redirects,
    removeRedirect,
    removeRule,
    saveRedirects,
    saveEmailSettings,
    saving,
    savingEmailSettings,
    sentCleanerEnabled,
    signOut,
    success,
    summary,
    token,
  }
})
