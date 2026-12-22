// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

// Continuidade com o Textus (nome do PText na versão 0.1.0). Os dados são COPIADOS para os nomes
// novos: nada do Textus é apagado ou alterado, e nada que o PText já tenha é sobrescrito.
namespace LegacyMigration {
    // Associações de arquivos do usuário (mimeapps.list): troca o atalho antigo pelo novo, sem
    // mexer em mais nada no arquivo. Não faz nada se o antigo não aparecer.
    void fileAssociations();
    // Configurações, arquivos recentes, sessão e cópias de recuperação. Chamar antes de criar
    // Settings, DocumentManager e RecoveryManager.
    void userData();
}
