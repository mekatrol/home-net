<script setup lang="ts">
import { onMounted } from 'vue'
import { storeToRefs } from 'pinia'

import { useRedirectStore } from '@/stores/redirects'

const redirectStore = useRedirectStore()

const { dropSpam, emailSettingsError, emailSettingsSuccess, savingEmailSettings } =
  storeToRefs(redirectStore)

const { loadEmailSettings, saveEmailSettings } = redirectStore

onMounted(() => {
  void loadEmailSettings()
})
</script>

<template>
  <section class="panel">
    <div class="section-header">
      <div>
        <h2>Admin settings</h2>
        <p>System-wide email processing options.</p>
      </div>
      <div class="auth-actions">
        <button class="secondary" @click="loadEmailSettings">Reload</button>
        <button @click="saveEmailSettings" :disabled="savingEmailSettings">Save settings</button>
      </div>
    </div>

    <p v-if="emailSettingsError" class="message error section-message">{{ emailSettingsError }}</p>
    <p v-if="emailSettingsSuccess" class="message success section-message">
      {{ emailSettingsSuccess }}
    </p>

    <label class="toggle-row">
      <input v-model="dropSpam" type="checkbox" />
      <span>
        <strong>Send detected spam to dropped</strong>
        <small>Resumed dropped emails bypass spam quarantine once so false positives can be delivered.</small>
      </span>
    </label>
  </section>
</template>
